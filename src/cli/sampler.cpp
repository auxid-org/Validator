// auxid: finds out where a program spends its time or memory, from inside of it. `auxid profile` compiles this for the
// computer that it runs on, and loads it into the program.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// Time: about every millisecond, a thread of its own looks which other threads have computed since the last time, and
// takes their call stacks. Each stack counts as much as the thread has computed. This needs no rights, unlike perf.
// Memory: malloc and free are replaced, and every call counts for its call stack.
//
// Nothing here may use the heap of the program, so all memory comes from mmap.

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <initializer_list>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>

#if defined(__APPLE__)
#  include <mach-o/dyld.h>
#  include <mach-o/loader.h>
#  include <mach/mach.h>
#  include <malloc/malloc.h>
#else
#  include <dirent.h>
#  include <fcntl.h>
#  include <link.h>
#  include <semaphore.h>
#  include <sys/syscall.h>
#  include <ucontext.h>
#  include <unwind.h>
#endif

namespace
{
  constexpr int DEPTH = 128;

  struct Stack
  {
    uint64_t hash;
    int64_t weight; // Nanoseconds, or bytes in total.
    int64_t count;  // How often, or how many blocks.
    int64_t live;   // Bytes that are not freed yet.
    int64_t peak;   // The same when the program used the most.
    int size;
    uintptr_t frames[1]; // As many as `size`, the innermost first.
  };

  template<typename T> auto fresh(size_t count) -> T *
  {
    void *p = mmap(nullptr, count * sizeof(T), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    return p == MAP_FAILED ? nullptr : static_cast<T *>(p);
  }

  constexpr size_t SLOTS = 1U << 18;
  Stack **stacks;
  size_t stack_count;
  char *room;
  size_t room_left;
  int64_t lost; // What could not be stored.

  auto stack_of(const uintptr_t *frames, int size) -> Stack *
  {
    uint64_t hash = 1469598103934665603U;
    for (int i = 0; i < size; ++i)
      hash = (hash ^ frames[i]) * 1099511628211U;
    size_t at = (hash ^ (hash >> 32)) % SLOTS;
    for (; stacks[at]; at = (at + 1) % SLOTS)
      if (stacks[at]->hash == hash && stacks[at]->size == size &&
          std::memcmp(stacks[at]->frames, frames, static_cast<size_t>(size) * sizeof(uintptr_t)) == 0)
        return stacks[at];
    if (stack_count > SLOTS / 2)
      return nullptr;
    const size_t bytes = (sizeof(Stack) + static_cast<size_t>(size) * sizeof(uintptr_t) + 15) & ~size_t{15};
    if (room_left < bytes)
    {
      constexpr size_t MORE = 1U << 22;
      room = fresh<char>(MORE);
      room_left = room ? MORE : 0;
      if (!room)
        return nullptr;
    }
    auto *s = reinterpret_cast<Stack *>(room);
    room += bytes;
    room_left -= bytes;
    s->hash = hash;
    s->size = size;
    std::memcpy(s->frames, frames, static_cast<size_t>(size) * sizeof(uintptr_t));
    stacks[at] = s;
    ++stack_count;
    return s;
  }

  auto now(clockid_t clock) -> int64_t
  {
    timespec t{};
    return clock_gettime(clock, &t) == 0 ? t.tv_sec * int64_t{1000000000} + t.tv_nsec : -1;
  }

  const char *output;
  char output_path[4096];
  int64_t began;
  int64_t used_before; // By the program loader.
  int64_t limit;       // In nanoseconds. 0 is none.
  pid_t process;
  bool memory;
  std::atomic<bool> stop;     // Somebody pressed Ctrl+C, or it was killed.
  std::atomic<bool> finished; // Only one thread writes the results.
  thread_local bool inside __attribute__((tls_model("initial-exec")));

  // ---- The threads of this process, and where they are

#if defined(__APPLE__)
  auto read_pair(uintptr_t from, uintptr_t (&to)[2]) -> bool
  {
    vm_size_t got = 0;
    return vm_read_overwrite(mach_task_self(), from, sizeof(to), reinterpret_cast<vm_address_t>(&to), &got) ==
               KERN_SUCCESS &&
           got == sizeof(to);
  }

  // On macOS, everything keeps frame pointers.
  auto walk(uintptr_t frame, uintptr_t *out, int size) -> int
  {
    while (size < DEPTH && frame != 0 && frame % sizeof(uintptr_t) == 0)
    {
      uintptr_t pair[2];
      if (!read_pair(frame, pair) || pair[1] < 4096)
        break;
      out[size++] = pair[1];
      if (pair[0] <= frame)
        break;
      frame = pair[0];
    }
    return size;
  }

  auto stack_here(uintptr_t *out) -> int
  {
    return walk(reinterpret_cast<uintptr_t>(__builtin_frame_address(0)), out, 0);
  }
#else
  struct Walk
  {
    uintptr_t *out;
    int size;
  };

  auto step(_Unwind_Context *context, void *data) -> _Unwind_Reason_Code
  {
    auto *w = static_cast<Walk *>(data);
    const uintptr_t ip = _Unwind_GetIP(context);
    if (ip == 0 || w->size == DEPTH)
      return _URC_END_OF_STACK;
    w->out[w->size++] = ip;
    return _URC_NO_REASON;
  }

  auto stack_here(uintptr_t *out) -> int
  {
    Walk w{out, 0};
    _Unwind_Backtrace(step, &w);
    return w.size;
  }

  // A thread is asked with a signal, and answers in its handler. `state` says whose turn it is, because an answer can
  // come after nobody waits for it any more.
  enum State : int
  {
    NOBODY,
    ASKED,
    ANSWERING
  };

  std::atomic<int> state;
  std::atomic<int> question;
  uintptr_t answer[DEPTH];
  int answer_size;
  sem_t answered;

  auto on_signal(int /*unused*/, siginfo_t *info, void *context) -> void
  {
    const int error = errno;
    int expected = ASKED;
    if (info->si_code == SI_QUEUE && info->si_value.sival_int == question.load() &&
        state.compare_exchange_strong(expected, ANSWERING))
    {
      const auto *machine = &static_cast<ucontext_t *>(context)->uc_mcontext;
#  if defined(__x86_64__)
      const auto ip = static_cast<uintptr_t>(machine->gregs[REG_RIP]);
#  else
      const auto ip = static_cast<uintptr_t>(machine->pc);
#  endif
      const int size = stack_here(answer);
      // Without this handler.
      int first = 0;
      while (first < size && answer[first] != ip)
        ++first;
      if (first == size)
      {
        answer[0] = ip;
        answer_size = 1;
      }
      else
      {
        answer_size = size - first;
        std::memmove(answer, answer + first, static_cast<size_t>(answer_size) * sizeof(uintptr_t));
      }
      sem_post(&answered);
    }
    errno = error;
  }

  auto ask(pid_t thread) -> int
  {
    siginfo_t info{};
    info.si_signo = SIGPROF;
    info.si_code = SI_QUEUE;
    info.si_pid = process;
    info.si_uid = getuid();
    info.si_value.sival_int = ++question;
    state = ASKED;
    if (syscall(SYS_rt_tgsigqueueinfo, process, thread, SIGPROF, &info) != 0)
    {
      state = NOBODY;
      return 0;
    }
    timespec until{};
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_nsec += 20000000;
    if (until.tv_nsec >= 1000000000)
    {
      until.tv_nsec -= 1000000000;
      ++until.tv_sec;
    }
    int code = 0;
    while ((code = sem_timedwait(&answered, &until)) != 0 && errno == EINTR)
      ;
    if (code != 0)
    {
      int expected = ASKED;
      if (state.compare_exchange_strong(expected, NOBODY))
        return 0; // It blocks the signal, or is gone.
      while (sem_wait(&answered) != 0)
        ;
    }
    state = NOBODY;
    return answer_size;
  }
#endif

  struct Thread
  {
    uint64_t id;
    int64_t used;
  };

  constexpr size_t THREADS = 1U << 14;
  Thread *threads;

  // How much this thread has computed since the last call. -1 if there are too many threads.
  auto since_last(uint64_t id, int64_t used) -> int64_t
  {
    size_t at = (id * 2654435761U) % THREADS;
    for (size_t tries = 0; tries < THREADS; ++tries, at = (at + 1) % THREADS)
      if (threads[at].id == id || threads[at].id == 0)
      {
        // A number can be used again by another thread, which starts at 0.
        const int64_t before = threads[at].id == id && threads[at].used <= used ? threads[at].used : 0;
        threads[at] = {id, used};
        return used - before;
      }
    return -1;
  }

  auto count_time(const uintptr_t *frames, int size, int64_t time) -> void
  {
    if (Stack *s = size > 0 ? stack_of(frames, size) : nullptr)
    {
      s->weight += time;
      ++s->count;
    }
    else
      lost += time;
  }

  constexpr int64_t SMALLEST = 200000; // Less than this is looked at next time.

#if defined(__APPLE__)
  auto look(bool only_remember) -> void
  {
    static uintptr_t frames[DEPTH];
    const mach_port_t self = pthread_mach_thread_np(pthread_self());
    thread_act_array_t all = nullptr;
    mach_msg_type_number_t count = 0;
    if (task_threads(mach_task_self(), &all, &count) != KERN_SUCCESS)
      return;
    for (mach_msg_type_number_t i = 0; i < count; ++i)
    {
      const thread_act_t t = all[i];
      thread_basic_info_data_t info{};
      mach_msg_type_number_t n = THREAD_BASIC_INFO_COUNT;
      if (t != self && thread_info(t, THREAD_BASIC_INFO, reinterpret_cast<thread_info_t>(&info), &n) == KERN_SUCCESS)
      {
        const int64_t used = (int64_t{info.user_time.seconds} + info.system_time.seconds) * 1000000000 +
                             (int64_t{info.user_time.microseconds} + info.system_time.microseconds) * 1000;
        size_t at = (uint64_t{t} * 2654435761U) % THREADS;
        while (threads[at].id != t && threads[at].id != 0)
          at = (at + 1) % THREADS;
        const int64_t before = threads[at].id == t && threads[at].used <= used ? threads[at].used : 0;
        if (only_remember || used - before >= SMALLEST)
        {
          const int64_t time = since_last(t, used);
          int size = 0;
          if (!only_remember && thread_suspend(t) == KERN_SUCCESS)
          {
#  if defined(__aarch64__)
            arm_thread_state64_t s{};
            mach_msg_type_number_t words = ARM_THREAD_STATE64_COUNT;
            if (thread_get_state(t, ARM_THREAD_STATE64, reinterpret_cast<thread_state_t>(&s), &words) == KERN_SUCCESS)
            {
              frames[size++] = arm_thread_state64_get_pc(s);
              // A function that calls nothing may have no frame. Its caller is only in this register then. Otherwise,
              // it is a place in this function or the caller that the frame names too, and the reader leaves it out.
              const uintptr_t link = arm_thread_state64_get_lr(s) & 0x7fffffffffffU;
              const int begin = size;
              size = walk(arm_thread_state64_get_fp(s), frames, size);
              if (link > 4096 && size < DEPTH && (size == begin || frames[begin] != link))
              {
                std::memmove(frames + begin + 1, frames + begin, static_cast<size_t>(size - begin) * sizeof(uintptr_t));
                frames[begin] = link | (uintptr_t{1} << 63); // Not sure.
                ++size;
              }
            }
#  else
            x86_thread_state64_t s{};
            mach_msg_type_number_t words = x86_THREAD_STATE64_COUNT;
            if (thread_get_state(t, x86_THREAD_STATE64, reinterpret_cast<thread_state_t>(&s), &words) == KERN_SUCCESS)
            {
              frames[size++] = s.__rip;
              size = walk(s.__rbp, frames, size);
            }
#  endif
            thread_resume(t);
          }
          if (!only_remember && time > 0)
            count_time(frames, size, time);
        }
      }
      mach_port_deallocate(mach_task_self(), t);
    }
    vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(all), count * sizeof(thread_act_t));
  }
#else
  auto look(bool only_remember) -> void
  {
    alignas(8) static char buffer[1U << 15];
    static const int dir = open("/proc/self/task", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    const auto self = static_cast<pid_t>(syscall(SYS_gettid));
    lseek(dir, 0, SEEK_SET);
    long got = 0;
    while ((got = syscall(SYS_getdents64, dir, buffer, sizeof(buffer))) > 0)
      for (long at = 0; at < got;)
      {
        const auto *e = reinterpret_cast<const dirent64 *>(buffer + at);
        at += e->d_reclen;
        const auto thread = static_cast<pid_t>(std::strtol(e->d_name, nullptr, 10));
        if (thread <= 0 || thread == self)
          continue;
        // The clock of the time that another thread has computed. See clock_getcpuclockid(3).
        const int64_t used = now(static_cast<clockid_t>((~static_cast<unsigned>(thread) << 3U) | 6U));
        if (used < 0)
          continue;
        const auto id = static_cast<uint64_t>(thread);
        size_t place = (id * 2654435761U) % THREADS;
        while (threads[place].id != id && threads[place].id != 0)
          place = (place + 1) % THREADS;
        const int64_t before = threads[place].id == id && threads[place].used <= used ? threads[place].used : 0;
        if (!only_remember && used - before < SMALLEST)
          continue;
        const int64_t time = since_last(id, used);
        if (!only_remember && time > 0)
          count_time(answer, ask(thread), time);
      }
  }
#endif

  // ---- The results

  auto write_modules(FILE *f) -> void
  {
#if defined(__APPLE__)
    for (uint32_t i = 0; i < _dyld_image_count(); ++i)
    {
      const auto *h = reinterpret_cast<const mach_header_64 *>(_dyld_get_image_header(i));
      const auto slide = static_cast<uintptr_t>(_dyld_get_image_vmaddr_slide(i));
      const auto *c = reinterpret_cast<const load_command *>(h + 1);
      for (uint32_t n = 0; h && n < h->ncmds; ++n)
      {
        const auto *s = reinterpret_cast<const segment_command_64 *>(c);
        if (c->cmd == LC_SEGMENT_64 && std::strcmp(s->segname, "__TEXT") == 0)
          std::fprintf(f, "module %zx %zx %zx %s\n", static_cast<size_t>(s->vmaddr + slide),
                       static_cast<size_t>(s->vmaddr + slide + s->vmsize), static_cast<size_t>(slide),
                       _dyld_get_image_name(i));
        c = reinterpret_cast<const load_command *>(reinterpret_cast<const char *>(c) + c->cmdsize);
      }
    }
#else
    dl_iterate_phdr(
        [](dl_phdr_info *info, size_t /*unused*/, void *data) -> int {
          char self[4096] = {};
          const char *name = info->dlpi_name;
          if (!name || !*name) // The program itself.
            name = readlink("/proc/self/exe", self, sizeof(self) - 1) > 0 ? self : "?";
          for (int i = 0; i < info->dlpi_phnum; ++i)
            if (const auto &h = info->dlpi_phdr[i]; h.p_type == PT_LOAD && (h.p_flags & PF_X) != 0)
              std::fprintf(static_cast<FILE *>(data), "module %zx %zx %zx %s\n",
                           static_cast<size_t>(info->dlpi_addr + h.p_vaddr),
                           static_cast<size_t>(info->dlpi_addr + h.p_vaddr + h.p_memsz),
                           static_cast<size_t>(info->dlpi_addr), name);
          return 0;
        },
        f);
#endif
  }

  pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

  auto finish() -> void
  {
    if (finished.exchange(true) || getpid() != process)
      return;
    inside = true;
    const int64_t wall = now(CLOCK_MONOTONIC) - began;
    const int64_t used = now(CLOCK_PROCESS_CPUTIME_ID) - used_before;
    FILE *f = std::fopen(output, "w");
    if (!f)
      return;
    std::fprintf(f, "auxid-profile 1\nmode %s\nwall %lld\nused %lld\nlost %lld\n", memory ? "memory" : "time",
                 static_cast<long long>(wall), static_cast<long long>(used), static_cast<long long>(lost));
    write_modules(f);
    pthread_mutex_lock(&lock);
    for (size_t i = 0; i < SLOTS; ++i)
      if (const Stack *s = stacks[i])
      {
        std::fprintf(f, "stack %lld %lld %lld %lld", static_cast<long long>(s->weight),
                     static_cast<long long>(s->count), static_cast<long long>(s->live),
                     static_cast<long long>(s->peak));
        for (int k = 0; k < s->size; ++k)
          std::fprintf(f, " %zx", static_cast<size_t>(s->frames[k]));
        std::fputc('\n', f);
      }
    pthread_mutex_unlock(&lock);
    // The names of functions in libraries of the system, which are not always files.
    for (size_t i = 0; i < SLOTS; ++i)
      if (const Stack *s = stacks[i])
        for (int k = 0; k < s->size && k < 24; ++k)
        {
          Dl_info info{};
          const uintptr_t at = s->frames[k] & ~(uintptr_t{1} << 63);
          if (dladdr(reinterpret_cast<const void *>(at), &info) != 0 && info.dli_sname)
            std::fprintf(f, "symbol %zx %s\n", static_cast<size_t>(at), info.dli_sname);
        }
    std::fputs("end\n", f);
    std::fclose(f);
  }

  auto watch(void * /*unused*/) -> void *
  {
    inside = true;
    unsigned random = 1;
    for (;;)
    {
      // Not always the same, or it could go in step with a loop of the program.
      random = random * 1103515245U + 12345U;
      const timespec pause{0, memory ? 10000000 : static_cast<long>(700000 + (random >> 16U) % 600000)};
      nanosleep(&pause, nullptr);
      if (finished)
        return nullptr;
      if (!memory)
        look(false);
      if (stop || (limit > 0 && now(CLOCK_MONOTONIC) - began > limit))
      {
        finish();
        std::fflush(stdout); // What the program has printed.
        _exit(0);
      }
    }
  }

  auto on_stop(int /*unused*/) -> void
  {
    stop = true;
  }

  // ---- Memory

  struct Block
  {
    uintptr_t at; // 0 is free, and 1 was used before.
    size_t size;
    Stack *from;
  };

  Block *blocks;
  size_t block_slots;
  size_t block_used; // Also counts those that were freed.
  int64_t live;
  int64_t highest;
  int64_t kept; // `highest` when the stacks were copied.

  auto place_of(uintptr_t at) -> size_t
  {
    return (at >> 4U) * 11400714819323198485U % block_slots;
  }

  auto put(const Block &b) -> void
  {
    size_t at = place_of(b.at);
    while (blocks[at].at > 1)
      at = (at + 1) % block_slots;
    block_used += blocks[at].at == 0;
    blocks[at] = b;
  }

  auto forget(void *p) -> void
  {
    pthread_mutex_lock(&lock);
    const auto wanted = reinterpret_cast<uintptr_t>(p);
    for (size_t at = place_of(wanted); blocks[at].at != 0; at = (at + 1) % block_slots)
      if (blocks[at].at == wanted)
      {
        live -= static_cast<int64_t>(blocks[at].size);
        if (blocks[at].from)
          blocks[at].from->live -= static_cast<int64_t>(blocks[at].size);
        blocks[at].at = 1;
        break;
      }
    pthread_mutex_unlock(&lock);
  }

  auto remember(void *p, size_t size) -> void
  {
    uintptr_t frames[DEPTH];
    const int depth = stack_here(frames);
    pthread_mutex_lock(&lock);
    if (block_used * 4 > block_slots * 3)
    {
      Block *old = blocks;
      const size_t old_slots = block_slots;
      if (Block *larger = fresh<Block>(block_slots * 2))
      {
        blocks = larger;
        block_slots *= 2;
        block_used = 0;
        for (size_t i = 0; i < old_slots; ++i)
          if (old[i].at > 1)
            put(old[i]);
        munmap(old, old_slots * sizeof(Block));
      }
    }
    Stack *s = stack_of(frames, depth);
    const auto bytes = static_cast<int64_t>(size);
    if (block_used + 1 < block_slots)
      put({reinterpret_cast<uintptr_t>(p), size, s});
    live += bytes;
    if (s)
    {
      s->weight += bytes;
      ++s->count;
      s->live += bytes;
    }
    else
      lost += bytes;
    if (live > highest)
    {
      highest = live;
      // Copying takes long, so the peak is only right to about 1%.
      if (highest - kept > highest / 100 + 1024)
      {
        kept = highest;
        for (size_t i = 0; i < SLOTS; ++i)
          if (stacks[i])
            stacks[i]->peak = stacks[i]->live;
      }
    }
    pthread_mutex_unlock(&lock);
  }

  // Whether this call is one of the program.
  auto counts() -> bool
  {
    return memory && !inside && !finished.load(std::memory_order_relaxed);
  }

  auto got(void *p, size_t size) -> void *
  {
    if (p && counts())
    {
      inside = true;
      remember(p, size);
      inside = false;
    }
    return p;
  }

  auto gone(void *p) -> void
  {
    if (p && counts())
    {
      inside = true;
      forget(p);
      inside = false;
    }
  }

  __attribute__((constructor)) auto start() -> void
  {
    const char *path = std::getenv("AUXID_PROFILE");
    if (!path || std::strlen(path) >= sizeof(output_path))
      return;
    std::strcpy(output_path, path);
    output = output_path;
    process = getpid();
    const char *what = std::getenv("AUXID_PROFILE_MEMORY");
    const char *seconds = std::getenv("AUXID_PROFILE_SECONDS");
    limit = seconds ? std::strtoll(seconds, nullptr, 10) * 1000000000 : 0;
    // Programs that this one starts are not meant.
    for (const char *name :
         {"AUXID_PROFILE", "AUXID_PROFILE_MEMORY", "AUXID_PROFILE_SECONDS", "LD_PRELOAD", "DYLD_INSERT_LIBRARIES"})
      unsetenv(name);
    stacks = fresh<Stack *>(SLOTS);
    threads = fresh<Thread>(THREADS);
    block_slots = 1U << 20;
    blocks = what ? fresh<Block>(block_slots) : nullptr;
    if (!stacks || !threads || (what && !blocks))
      return;
    for (const int s : {SIGINT, SIGTERM})
    {
      struct sigaction old{};
      if (sigaction(s, nullptr, &old) == 0 && old.sa_handler == SIG_DFL)
      {
        struct sigaction mine{};
        mine.sa_handler = on_stop;
        mine.sa_flags = SA_RESTART;
        sigaction(s, &mine, nullptr);
      }
    }
#if !defined(__APPLE__)
    // The first call loads libgcc, which must not happen in a signal handler.
    uintptr_t frames[DEPTH];
    stack_here(frames);
    sem_init(&answered, 0, 0);
    struct sigaction action{};
    action.sa_sigaction = on_signal;
    action.sa_flags = SA_SIGINFO | SA_RESTART | SA_ONSTACK;
    sigaction(SIGPROF, &action, nullptr);
#endif
    look(true);
    began = now(CLOCK_MONOTONIC);
    used_before = now(CLOCK_PROCESS_CPUTIME_ID);
    pthread_t thread{};
    // It gets no signals that are meant for the program.
    sigset_t every;
    sigset_t before;
    sigfillset(&every);
    pthread_sigmask(SIG_SETMASK, &every, &before);
    const bool runs = pthread_create(&thread, nullptr, watch, nullptr) == 0;
    pthread_sigmask(SIG_SETMASK, &before, nullptr);
    if (!runs)
      return;
    pthread_detach(thread);
    std::atexit(finish);
    memory = what != nullptr;
  }
} // namespace

#if defined(__APPLE__)
namespace
{
  // In a library that was loaded like this one, these calls are the real functions.
  auto my_malloc(size_t n) -> void *
  {
    return got(malloc(n), n);
  }

  auto my_calloc(size_t n, size_t each) -> void *
  {
    return got(calloc(n, each), n * each);
  }

  auto my_free(void *p) -> void
  {
    gone(p);
    free(p);
  }

  auto my_realloc(void *p, size_t n) -> void *
  {
    void *made = realloc(p, n);
    if (made)
      gone(p);
    return got(made, n);
  }

  auto my_aligned_alloc(size_t align, size_t n) -> void *
  {
    return got(aligned_alloc(align, n), n);
  }

  auto my_posix_memalign(void **p, size_t align, size_t n) -> int
  {
    const int code = posix_memalign(p, align, n);
    if (code == 0)
      got(*p, n);
    return code;
  }

  struct Replace
  {
    const void *with;
    const void *what;
  };

  __attribute__((used, section("__DATA,__interpose"))) const Replace replacements[] = {
      {reinterpret_cast<const void *>(my_malloc), reinterpret_cast<const void *>(malloc)},
      {reinterpret_cast<const void *>(my_calloc), reinterpret_cast<const void *>(calloc)},
      {reinterpret_cast<const void *>(my_free), reinterpret_cast<const void *>(free)},
      {reinterpret_cast<const void *>(my_realloc), reinterpret_cast<const void *>(realloc)},
      {reinterpret_cast<const void *>(my_aligned_alloc), reinterpret_cast<const void *>(aligned_alloc)},
      {reinterpret_cast<const void *>(my_posix_memalign), reinterpret_cast<const void *>(posix_memalign)},
  };
} // namespace
#elif defined(AUXID_MEMORY)
// The real functions of glibc.
extern "C"
{
  auto __libc_malloc(size_t n) -> void *;
  auto __libc_calloc(size_t n, size_t each) -> void *;
  auto __libc_realloc(void *p, size_t n) -> void *;
  auto __libc_memalign(size_t align, size_t n) -> void *;
  auto __libc_free(void *p) -> void;

  auto malloc(size_t n) noexcept -> void *
  {
    return got(__libc_malloc(n), n);
  }

  auto calloc(size_t n, size_t each) noexcept -> void *
  {
    return got(__libc_calloc(n, each), n * each);
  }

  auto free(void *p) noexcept -> void
  {
    gone(p);
    __libc_free(p);
  }

  auto realloc(void *p, size_t n) noexcept -> void *
  {
    // It is forgotten first, because another thread can get the same address right after.
    gone(p);
    return got(__libc_realloc(p, n), n);
  }

  auto memalign(size_t align, size_t n) noexcept -> void *
  {
    return got(__libc_memalign(align, n), n);
  }

  auto aligned_alloc(size_t align, size_t n) noexcept -> void *
  {
    return got(__libc_memalign(align, n), n);
  }

  auto posix_memalign(void **p, size_t align, size_t n) noexcept -> int
  {
    void *made = __libc_memalign(align, n);
    if (!made)
      return ENOMEM;
    *p = got(made, n);
    return 0;
  }
}
#endif
