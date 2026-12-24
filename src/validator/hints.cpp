// auxid-validator: lets Clang look for likely bugs, for --hints.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// Without lifetimes in the code, the borrow checker cannot tell a mistake from a missing mark. Clang has two checks
// that make do without them, because they may miss things: its static analyzer, and its lifetime warnings. Both are run
// on every file of the project as it is built.

#include "hints.hpp"

#include "system.hpp"

#include <llvm/Support/FileSystem.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <thread>

using namespace llvm;
namespace fs = std::filesystem;

namespace av
{
  namespace
  {
    // A line that Clang printed: "file:line:column: warning: text [name]".
    struct Message
    {
      std::string file;
      unsigned line = 0;
      unsigned column = 0;
      std::string kind;
      std::string text;
      std::string name;
    };

    struct Job
    {
      const HintCommand *command;
      bool analyzer;
      std::string log;
      int code = 0;
    };

    auto parse(StringRef line) -> std::optional<Message>
    {
      line = line.rtrim("\r");
      for (const StringRef kind : {"warning", "error", "note"})
      {
        const size_t at = line.find((": " + kind + ": ").str());
        if (at == StringRef::npos)
          continue;
        const auto [rest, column] = line.take_front(at).rsplit(':');
        const auto [file, number] = rest.rsplit(':');
        Message m;
        if (column.getAsInteger(10, m.column) || number.getAsInteger(10, m.line))
          continue;
        StringRef text = line.drop_front(at + kind.size() + 4);
        if (kind != "note" && text.ends_with("]"))
        {
          const auto [before, name] = text.drop_back().rsplit(" [");
          text = before;
          m.name = name.str();
        }
        m.file = file.str();
        m.kind = kind.str();
        m.text = text.str();
        return m;
      }
      return std::nullopt;
    }

    auto arguments(const HintCommand &c, bool analyzer) -> std::vector<std::string>
    {
      std::vector<std::string> args;
#if defined(__APPLE__)
      const char *sdk = std::getenv("SDKROOT");
      args.insert(args.end(), {"-isysroot", sdk ? sdk : "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk"});
#endif
      for (size_t i = 1; i < c.args.size(); ++i)
        if (c.args[i] != "-c" && c.args[i] != "-fsyntax-only")
          args.push_back(c.args[i]);
      // Before a "--", which only has file names after it.
      const auto end = std::find(args.begin(), args.end(), "--");
      std::vector<std::string> own = {"-Wno-everything",
                                      "-Wno-error",
                                      "-Wno-unknown-warning-option",
                                      "-Qunused-arguments",
                                      "-fno-caret-diagnostics",
                                      "-fno-color-diagnostics",
                                      "-ferror-limit=1"};
      if (analyzer)
        // A leak is no undefined behavior, and Clang often sees one where another object took the memory.
        own.insert(own.end(), {"--analyze", "--analyzer-output", "text", "-Xclang",
                               "-analyzer-disable-checker=deadcode,cplusplus.NewDeleteLeaks,security.insecureAPI"});
      else
        own.insert(own.end(), {"-fsyntax-only", "-Wlifetime-safety", "-Wdangling", "-Wreturn-stack-address",
                               "-Wuninitialized", "-Wsometimes-uninitialized"});
      args.insert(end, own.begin(), own.end());
      return args;
    }

    auto text_of(const std::string &path) -> std::string
    {
      auto file = MemoryBuffer::getFile(path);
      return file ? to_utf8((*file)->getBuffer()) : std::string();
    }

    // The name in a source file at this place, if there is one.
    auto name_at(const Message &m) -> std::string
    {
      auto file = MemoryBuffer::getFile(m.file);
      if (!file)
        return "";
      StringRef text = (*file)->getBuffer();
      for (unsigned i = 1; i < m.line; ++i)
        text = text.split('\n').second;
      return text.split('\n')
          .first.drop_front(std::min<size_t>(m.column - 1, text.split('\n').first.size()))
          .take_while([](unsigned char c) { return std::isalnum(c) || c == '_'; })
          .str();
    }

    auto is_noise(const Message &m, const std::vector<Message> &notes) -> bool
    {
      // The analyzer has one checker for all mistakes with malloc.
      if (StringRef(m.text).contains_insensitive("leak"))
        return true;
      // Clang itself says that these may be wrong, because the value was moved to a place that lives longer.
      if (StringRef(m.name).ends_with("-moved"))
        return true;
      // Clang takes a container for a borrow of itself. In `v.clear(); v.push_back(1);` it then warns about `v`.
      if (m.name == "-Wlifetime-safety-invalidation")
        for (const Message &n : notes)
          if (n.text == "later used here")
            if (const std::string name = name_at(n); !name.empty() && StringRef(m.text).contains("'" + name + "'"))
              return true;
      return false;
    }

    // Steps of the analyzer that only repeat what the code says.
    auto is_step(StringRef text) -> bool
    {
      for (const StringRef s : {"Taking ", "Entering loop", "Entered call", "Calling ", "Returning ", "Loop condition",
                                "Looping back", "Left side of", "Right side of", "Execution "})
        if (text.starts_with(s))
          return true;
      return false;
    }

    class Reader
    {
  public:
      explicit Reader(Results &results) : m_results(results)
      {
        std::error_code failed;
        for (const auto &[name, _] : results.sources)
          m_files.emplace(fs::weakly_canonical(name, failed).string(), name);
        for (const Diagnostic &d : results.diagnostics)
          if (d.error)
            m_taken.emplace(d.file, d.line);
      }

      auto read(const std::string &log, const std::string &directory) -> void
      {
        std::vector<Message> notes;
        std::optional<Message> last;
        SmallVector<StringRef> lines;
        const std::string text = text_of(log);
        StringRef(text).split(lines, '\n');
        for (const StringRef line : lines)
        {
          auto m = parse(line);
          if (!m)
            continue;
          if (fs::path(m->file).is_relative())
            m->file = (fs::path(directory) / m->file).string();
          if (m->kind == "note")
          {
            notes.push_back(std::move(*m));
            continue;
          }
          add(last, notes);
          last = std::move(m);
          notes.clear();
        }
        add(last, notes);
      }

      unsigned found = 0;

  private:
      Results &m_results;
      std::map<std::string, std::string> m_files;         // Those of the project, by their full path.
      std::set<std::pair<std::string, unsigned>> m_taken; // Lines that already have a report.

      auto name_of(const std::string &file) const -> std::optional<std::string>
      {
        std::error_code failed;
        const auto at = m_files.find(fs::weakly_canonical(file, failed).string());
        return at == m_files.end() ? std::nullopt : std::optional(at->second);
      }

      auto add(const std::optional<Message> &m, const std::vector<Message> &notes) -> void
      {
        if (!m || m->kind != "warning")
          return;
        const auto file = name_of(m->file);
        if (!file || is_noise(*m, notes) || !m_taken.emplace(*file, m->line).second)
          return;
        Diagnostic d{*file, m->line, m->column, false, "likely-bug", m->text + " (Clang: " + m->name + ")", {}};
        for (const Message &n : notes)
          if (!is_step(n.text) && n.text != m->text)
            d.notes.push_back({name_of(n.file).value_or(n.file), n.line, n.text});
        m_results.diagnostics.push_back(std::move(d));
        ++found;
      }
    };
  } // namespace

  auto find_hints(Results &results, const std::vector<HintCommand> &commands, const std::string &compiler) -> HintResult
  {
    const auto program = find_program(compiler);
    SmallString<128> dir;
    if (!program || sys::fs::createUniqueDirectory("auxid-hints", dir))
    {
      errs() << "--hints needs Clang, and '" << compiler << "' was not found\n";
      return {false, ""};
    }
    const std::string base = dir.str().str();
    const auto start = [&](const std::vector<std::string> &args, const std::string &log) -> int {
      std::vector<StringRef> refs = {*program};
      refs.insert(refs.end(), args.begin(), args.end());
      return sys::ExecuteAndWait(*program, refs, std::nullopt, {StringRef(), StringRef(log), StringRef(log)});
    };
    const auto finish = [&](bool ran, std::string summary) -> HintResult {
      sys::fs::remove_directories(base);
      return {ran, std::move(summary)};
    };
    if (start({"--version"}, base + "/version.txt") != 0 ||
        !StringRef(text_of(base + "/version.txt")).contains("clang"))
    {
      errs() << "--hints needs Clang, but this is built with " << compiler << ". Set CXX to use another one\n";
      return finish(false, "");
    }

    std::vector<Job> jobs;
    for (const HintCommand &c : commands)
      for (const bool analyzer : {false, true})
        jobs.push_back({&c, analyzer, base + "/" + std::to_string(jobs.size()) + ".txt"});

    // Commands have paths from their own directory, and that belongs to the whole process. So one directory at a time.
    std::map<std::string, std::vector<Job *>> by_directory;
    for (Job &j : jobs)
      by_directory[j.command->directory].push_back(&j);
    std::error_code failed;
    const fs::path home = fs::current_path(failed);
    // Each can take as much memory as a build of the file, so not on all processors.
    const unsigned threads = std::max(1U, std::thread::hardware_concurrency() / 2);
    for (const auto &[directory, some] : by_directory)
    {
      fs::current_path(directory, failed);
      std::atomic<size_t> next = 0;
      std::vector<std::thread> workers;
      for (unsigned i = 0; i < threads; ++i)
        workers.emplace_back([&] {
          for (size_t at = next++; at < some.size(); at = next++)
            some[at]->code = start(arguments(*some[at]->command, some[at]->analyzer), some[at]->log);
        });
      for (std::thread &w : workers)
        w.join();
    }
    fs::current_path(home, failed);

    Reader reader(results);
    bool ran = true;
    for (const Job &j : jobs)
      if (j.code == 0)
        reader.read(j.log, j.command->directory);
      else if (ran) // The others most likely fail for the same reason.
      {
        errs() << text_of(j.log) << "Clang could not look for likely bugs in " << j.command->file << "\n";
        ran = false;
      }
    if (!ran)
      return finish(false, "");
    return finish(true, "hints: " + std::to_string(reader.found) +
                            (reader.found == 1 ? " likely bug" : " likely bugs") + " in " +
                            std::to_string(commands.size()) + (commands.size() == 1 ? " file" : " files"));
  }
} // namespace av
