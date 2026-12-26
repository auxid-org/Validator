// auxid-validator: builds the C++20 modules that the checked files need.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// Only the Clang that made a compiled module can read it, and the annotations are only in there if the macros were on.
// So most builds leave modules that the validator cannot use. It then compiles them again, with the Clang inside the
// validator. All it needs is the compile command of each file, which exists as soon as the project is configured.

#include "modules.hpp"

#include "../shared/system.hpp"

#include <clang/Basic/Builtins.h>
#include <clang/Basic/FileManager.h>
#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendActions.h>
#include <clang/Frontend/TextDiagnosticPrinter.h>
#include <clang/Lex/DependencyDirectivesScanner.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Lex/PreprocessorOptions.h>
#include <clang/Serialization/ASTReader.h>
#include <clang/Serialization/ModuleCache.h>
#include <clang/Tooling/Tooling.h>
#include <llvm/Support/BLAKE3.h>
#include <llvm/Support/Compression.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/FileUtilities.h>
#include <llvm/Support/Process.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <set>

using namespace clang;
using namespace clang::tooling;
namespace fs = std::filesystem;
namespace scan = clang::dependency_directives_scan;

namespace av
{
  namespace
  {
    constexpr llvm::StringRef MODULE_FILE = "-fmodule-file=";
    constexpr llvm::StringRef MODULE_OUTPUT = "-fmodule-output=";

    // One compile command, and what its file says about modules.
    struct Command
    {
      std::string file;
      std::string directory;
      std::string object;
      CommandLineArguments args;
      std::string name;                         // Of the module or partition that others can import from it.
      std::vector<std::string> imports;         // Everything it names, even inside an #if that is off.
      std::string output;                       // Where the build puts the compiled module,
      std::map<std::string, std::string> given; // and where it finds the others.
      std::string built;                        // Where the validator put it.
      bool tried = false;
    };

    auto full_path(const std::string &path, const std::string &directory) -> std::string
    {
      return (fs::path(directory) / path).lexically_normal().string();
    }

    // Finds the module declarations and imports in the text of a file.
    auto read_names(llvm::StringRef text, Command &c) -> void
    {
      if (!text.contains("module") && !text.contains("import"))
        return;
      llvm::SmallVector<scan::Token> tokens;
      llvm::SmallVector<scan::Directive> directives;
      if (scanSourceForDependencyDirectives(text, tokens, directives))
        return;
      std::string primary; // Without the partition.
      for (const scan::Directive &d : directives)
      {
        const bool declares = d.Kind == scan::cxx_module_decl || d.Kind == scan::cxx_export_module_decl;
        if (!declares && d.Kind != scan::cxx_import_decl && d.Kind != scan::cxx_export_import_decl)
          continue;
        std::string name;
        bool started = false;
        for (const scan::Token &t : d.Tokens)
        {
          const llvm::StringRef word = text.substr(t.Offset, t.Length);
          if (!started)
            started = word == "module" || word == "import";
          else if (t.isOneOf(tok::raw_identifier, tok::identifier, tok::period, tok::colon) || word == ":" ||
                   word == ".")
            name += word.str();
          else
            break; // The end, an attribute, or a header.
        }
        if (name.empty() || name == ":private")
          continue;
        if (!declares)
          c.imports.push_back(name[0] == ':' ? primary + name : name);
        else
        {
          primary = name.substr(0, name.find(':'));
          if (d.Kind == scan::cxx_export_module_decl || name != primary)
            c.name = name;
          else
            c.imports.push_back(primary); // What implements a module sees its interface.
        }
      }
    }

    // The directory of the CMake target that an object belongs to, such as src/CMakeFiles/libauxid.dir/.
    auto target_of(const std::string &object) -> std::string
    {
      const size_t at = object.find(".dir/");
      return at == std::string::npos ? "" : object.substr(0, at + 5);
    }

    auto is_about_modules(llvm::StringRef arg) -> bool
    {
      for (const llvm::StringRef s : {MODULE_FILE, MODULE_OUTPUT, llvm::StringRef("-fmodules-ts"),
                                      llvm::StringRef("-fmodule-mapper="), llvm::StringRef("-fdeps-format=")})
        if (arg.starts_with(s))
          return true;
      return arg.starts_with("@") && arg.ends_with(".modmap"); // Only there after a build.
    }

    // Reads a text like a compiler does, and keeps its words. Also the names of all builtin functions.
    class ReadWords : public PreprocessorFrontendAction
    {
  public:
      ReadWords(std::string *words, std::vector<std::string> *builtins) : m_words(words), m_builtins(builtins)
      {
      }

      void ExecuteAction() override
      {
        Preprocessor &pp = getCompilerInstance().getPreprocessor();
        for (const auto &name : pp.getIdentifierTable())
          if (const unsigned id = name.second->getBuiltinID(); id != 0 && id < Builtin::FirstTSBuiltin)
            m_builtins->push_back(name.first().str());
        pp.EnterMainSourceFile();
        Token t;
        for (pp.Lex(t); t.isNot(tok::eof); pp.Lex(t))
          *m_words += pp.getSpelling(t) + "\n";
      }

  private:
      std::string *m_words;
      std::vector<std::string> *m_builtins;
    };

    // A module has numbers for the builtin functions, such as __builtin_trap, and not their names. A Linux system can
    // take some out of its Clang, which gives the others new numbers, and the version still looks the same. So both
    // compilers are asked which ones they have.
    auto has_same_builtins(const std::string &compiler) -> bool
    {
      const std::vector<std::string> args = {"-std=gnu++20"};
      std::string ours;
      std::vector<std::string> names;
      if (!runToolOnCodeWithArgs(std::make_unique<ReadWords>(&ours, &names), "", args, "empty.cpp"))
        return false;
      llvm::sort(names);
      std::string question;
      for (size_t i = 0; i < names.size(); ++i)
        question += "#if __has_builtin(" + names[i] + ")\nhas_" + std::to_string(i) + "\n#endif\n";
      ours.clear();
      std::vector<std::string> again;
      if (names.empty() ||
          !runToolOnCodeWithArgs(std::make_unique<ReadWords>(&ours, &again), question, args, "all.cpp"))
        return false;

      const auto program = find_program(compiler);
      llvm::SmallString<128> in;
      llvm::SmallString<128> out;
      if (!program || llvm::sys::fs::createTemporaryFile("auxid-builtins", "cpp", in))
        return false;
      const llvm::FileRemover remove_in(in);
      if (llvm::sys::fs::createTemporaryFile("auxid-builtins", "txt", out))
        return false;
      const llvm::FileRemover remove_out(out);
      {
        std::error_code failed;
        llvm::raw_fd_ostream(in, failed) << question;
      }
      const std::vector<llvm::StringRef> command = {*program, "-E", "-P", args[0], in};
      if (llvm::sys::ExecuteAndWait(*program, command, std::nullopt,
                                    {llvm::StringRef(), llvm::StringRef(out), llvm::StringRef()}) != 0)
        return false;
      const auto text = llvm::MemoryBuffer::getFile(out);
      if (!text)
        return false;
      std::string theirs;
      llvm::SmallVector<llvm::StringRef> lines;
      (*text)->getBuffer().split(lines, '\n', -1, false);
      for (const llvm::StringRef line : lines)
        if (!line.trim().empty())
          theirs += line.trim().str() + "\n";
      return ours == theirs;
    }

    // The compiler of a command, which can have a program such as ccache in front.
    auto compiler_of(const CommandLineArguments &args) -> std::string
    {
      for (const std::string &arg : args)
      {
        if (llvm::StringRef(arg).starts_with("-"))
          break;
        if (llvm::StringRef(file_name(arg)).contains("clang"))
          return arg;
      }
      return "";
    }

    // Why the validator cannot use a compiled module of the build. Empty if it can.
    auto problem_with(const std::string &path) -> std::string
    {
      struct Listener : ASTReaderListener
      {
        fs::file_time_type made;
        bool same_clang = true;
        bool marked = false;
        std::string newer;

        auto ReadFullVersionInformation(StringRef version) -> bool override
        {
          same_clang = !ASTReaderListener::ReadFullVersionInformation(version);
          return !same_clang;
        }

        auto ReadPreprocessorOptions(const PreprocessorOptions &o, StringRef, bool, bool, std::string &)
            -> bool override
        {
          for (const auto &[macro, undefined] : o.Macros)
            marked = marked || (!undefined && StringRef(macro).starts_with("__auxid_validator__"));
          return false;
        }

        auto needsInputFileVisitation() -> bool override
        {
          return true;
        }

        // Clang calls this one for modules, and not visitInputFile.
        auto visitInputFileAsRequested(StringRef, StringRef name, bool, bool, time_t, bool) -> bool override
        {
          std::error_code failed;
          if (const auto time = fs::last_write_time(name.str(), failed); failed || time > made)
            newer = name.str();
          return newer.empty();
        }
      };

      std::error_code failed;
      Listener listener;
      listener.made = fs::last_write_time(path, failed);
      if (failed)
        return "the project was not built";
      FileManager files{FileSystemOptions()};
      PCHContainerOperations containers;
      const auto cache = createCrossProcessModuleCache();
      const bool bad = ASTReader::readASTFileControlBlock(path, files, *cache, *containers.getReaderOrNull("raw"),
                                                          false, listener, false);
      if (!listener.same_clang)
        return "another version of Clang made those of the build";
      if (!listener.newer.empty())
        return "those of the build are older than " + fs::path(listener.newer).filename().string();
      if (bad)
        return "those of the build could not be read";
      // Clang only notices when it needs the text inside, and then gives up on the file.
      if (!llvm::compression::zstd::isAvailable())
        if (const auto text = llvm::MemoryBuffer::getFile(path, false, false);
            text && (*text)->getBuffer().contains("\x28\xb5\x2f\xfd"))
          return "those of the build are compressed with zstd, which this validator was built without";
      return listener.marked ? "" : "those of the build were compiled without __auxid_validator__";
    }

    // Leaves out a precompiled header that the validator cannot read. CMake names its text as well, right after it:
    // -Xclang -include-pch -Xclang a.pch -Xclang -include -Xclang a.hxx. Without that, nothing can take its place.
    auto without_bad_header(CommandLineArguments args, const std::string &directory) -> CommandLineArguments
    {
      static std::map<std::string, bool> bad;
      for (size_t i = 0; i + 8 <= args.size(); ++i)
      {
        if (args[i] != "-Xclang" || args[i + 1] != "-include-pch" || args[i + 2] != "-Xclang" ||
            args[i + 4] != "-Xclang" || args[i + 5] != "-include")
          continue;
        const std::string path = full_path(args[i + 3], directory);
        const auto [at, fresh] = bad.try_emplace(path);
        if (fresh)
          at->second = !problem_with(path).empty();
        if (at->second)
          args.erase(args.begin() + static_cast<std::ptrdiff_t>(i), args.begin() + static_cast<std::ptrdiff_t>(i + 4));
        break;
      }
      return args;
    }
  } // namespace

  namespace
  {
    // A name for a text: two different ones do not get the same.
    auto digest(llvm::StringRef text) -> std::string
    {
      llvm::BLAKE3 hash;
      hash.update(text);
      return llvm::toHex(hash.final<16>(), true);
    }

    // The files that a compiled module was made from.
    auto inputs_of(const std::string &path, const std::string &directory) -> std::optional<std::set<std::string>>
    {
      struct Listener : ASTReaderListener
      {
        std::set<std::string> files;
        std::string directory;

        auto needsInputFileVisitation() -> bool override
        {
          return true;
        }

        auto needsSystemInputFileVisitation() -> bool override
        {
          return true;
        }

        auto visitInputFileAsRequested(StringRef, StringRef name, bool, bool, time_t, bool) -> bool override
        {
          files.insert(full_path(name.str(), directory));
          return true;
        }
      };

      Listener listener;
      listener.directory = directory;
      FileManager files{FileSystemOptions()};
      PCHContainerOperations containers;
      const auto cache = createCrossProcessModuleCache();
      if (ASTReader::readASTFileControlBlock(path, files, *cache, *containers.getReaderOrNull("raw"), false, listener,
                                             false))
        return std::nullopt;
      return listener.files;
    }

    // Keeps compiled modules between two runs, in <directory>/<source and object>/<command>-<what it read>.pcm, with a
    // list of what it read in <command>.txt. An old one would mean that old code is checked. So one is only used again
    // if the validator, the command and its environment are the same, and every file has the same time and contents,
    // also the modules that it imports. Nobody looks for a new header that would now be found first, and neither does
    // a build.
    class Kept
    {
  public:
      explicit Kept(std::string directory) : m_directory(std::move(directory))
      {
        llvm::raw_string_ostream out(m_validator);
        const std::string self = llvm::sys::fs::getMainExecutable(nullptr, nullptr);
        out << stamp(self) << "\n";
        for (const char *name :
             {"CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "SDKROOT", "MACOSX_DEPLOYMENT_TARGET"})
          out << name << "=" << llvm::sys::Process::GetEnv(name).value_or("") << "\n";
      }

      struct Place
      {
        std::string folder; // Of all versions of this module.
        std::string command;
        std::vector<std::string> imported;
      };

      auto place_of(const Command &c, const CommandLineArguments &args) const -> Place
      {
        std::string all = m_validator + c.directory + "\n";
        Place out;
        for (const std::string &arg : args)
        {
          all += arg + "\n";
          if (const llvm::StringRef a = arg; a.starts_with(MODULE_FILE))
          {
            const auto [name, path] = a.drop_front(MODULE_FILE.size()).split('=');
            out.imported.push_back(full_path((path.empty() ? name : path).str(), c.directory));
          }
        }
        out.folder = m_directory + "/" + digest(c.file + "\n" + c.object);
        out.command = digest(all);
        return out;
      }

      // The module that this command made before. Empty if there is none, or something has changed.
      auto find(const Place &p) -> std::string
      {
        const auto text = llvm::MemoryBuffer::getFile(p.folder + "/" + p.command + ".txt");
        if (!text)
          return "";
        llvm::SmallVector<llvm::StringRef> lines;
        (*text)->getBuffer().split(lines, '\n', -1, false);
        if (lines.size() < 2)
          return "";
        for (const llvm::StringRef line : llvm::drop_begin(lines))
          if (describe(line.split(' ').second.split(' ').second.split(' ').second.str()) != line)
            return "";
        const std::string path = p.folder + "/" + lines[0].str();
        return fs::exists(path) ? path : "";
      }

      // Puts a new module in its place. Empty if that is not possible, and then it stays where it is.
      auto keep(const Place &p, const std::string &made, const std::string &directory, fs::file_time_type started)
          -> std::string
      {
        auto inputs = inputs_of(made, directory);
        if (!inputs)
          return "";
        inputs->insert(p.imported.begin(), p.imported.end());
        std::string list;
        for (const std::string &file : *inputs)
        {
          // What changed while it was compiled may not be what was compiled. Some systems only count seconds.
          std::error_code failed;
          const auto time = fs::last_write_time(file, failed);
          const bool import = llvm::is_contained(p.imported, file);
          const std::string line = describe(file);
          if (failed || line.empty() || (!import && time + std::chrono::seconds(2) > started))
            return "";
          list += line + "\n";
        }
        const std::string name = p.command + "-" + digest(list) + ".pcm";
        std::string path = p.folder + "/" + name;
        if (llvm::sys::fs::rename(made, path) || !write(p.folder + "/" + p.command + ".txt", name + "\n" + list))
          return "";
        remove_old(p.folder);
        return path;
      }

      // A new file for the compiler to write to. Next to where it will be, so that it can be moved there at once.
      static auto start(const Place &p) -> std::string
      {
        llvm::SmallString<128> path;
        if (llvm::sys::fs::create_directories(p.folder) ||
            llvm::sys::fs::createUniqueFile(p.folder + "/new-%%%%%%%%.pcm", path))
          return "";
        return path.str().str();
      }

  private:
      static auto stamp(const std::string &file) -> std::string
      {
        llvm::sys::fs::file_status s;
        if (llvm::sys::fs::status(file, s))
          return "";
        return std::to_string(s.getSize()) + " " +
               std::to_string(s.getLastModificationTime().time_since_epoch().count());
      }

      // "size time contents path". Empty if it cannot be read.
      auto describe(const std::string &file) -> std::string
      {
        const auto [at, fresh] = m_seen.try_emplace(file);
        if (fresh && !file.empty() && file.find('\n') == std::string::npos)
        {
          const std::string before = stamp(file);
          const auto text = llvm::MemoryBuffer::getFile(file, false, false);
          if (text && !before.empty() && before == stamp(file))
            at->second = before + " " + digest((*text)->getBuffer()) + " " + file;
        }
        return at->second;
      }

      static auto write(const std::string &path, const std::string &text) -> bool
      {
        llvm::SmallString<128> made;
        int file = 0;
        if (llvm::sys::fs::createUniqueFile(path + "-%%%%%%%%", file, made))
          return false;
        {
          llvm::raw_fd_ostream out(file, true);
          out << text;
          out.close();
          if (out.has_error())
          {
            out.clear_error();
            llvm::sys::fs::remove(made);
            return false;
          }
        }
        return !llvm::sys::fs::rename(made, path);
      }

      // The last few stay, such as those of another configuration. Another validator may just be using a young one.
      static auto remove_old(const std::string &folder) -> void
      {
        std::vector<std::pair<fs::file_time_type, fs::path>> all;
        std::error_code failed;
        for (const auto &entry : fs::directory_iterator(folder, failed))
          all.emplace_back(entry.last_write_time(failed), entry.path());
        llvm::sort(all, std::greater<>());
        for (size_t i = 6; i < all.size(); ++i)
          if (all[i].first + std::chrono::minutes(10) < fs::file_time_type::clock::now())
            fs::remove(all[i].second, failed);
      }

      std::string m_directory;
      std::string m_validator;
      std::map<std::string, std::string> m_seen;
    };

    // How much it matters that two commands differ in this flag.
    auto weight_of(llvm::StringRef flag) -> size_t
    {
      static constexpr llvm::StringLiteral LANGUAGE[] = {"-std=",
                                                         "-stdlib=",
                                                         "--target=",
                                                         "-ffreestanding",
                                                         "-fhosted",
                                                         "-fno-builtin",
                                                         "-fbuiltin",
                                                         "-fexceptions",
                                                         "-frtti",
                                                         "-fno-exceptions",
                                                         "-fno-rtti",
                                                         "-nostdinc",
                                                         "-fno-threadsafe-statics"};
      if (llvm::any_of(LANGUAGE, [&](llvm::StringRef start) { return flag.starts_with(start); }))
        return 1000;
      return flag.starts_with("-") ? 1 : 0;
    }
  } // namespace

  struct Modules::State
  {
    std::optional<Kept> kept;
    std::vector<Command> commands;
    std::map<std::string, std::vector<size_t>> by_name; // Two targets can compile the same module.
    std::vector<std::string> extra;
    llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> disk;
    std::string directory; // Where the built ones are. Empty if none are.
    std::string why;
    unsigned built = 0;
    std::string failures; // What Clang said about those that could not be compiled.

    // The command that compiles the module that `c` means by `name`.
    auto find(const Command &c, const std::string &name) const -> std::optional<size_t>
    {
      const auto at = by_name.find(name);
      if (at == by_name.end())
        return std::nullopt;
      if (const auto given = c.given.find(name); given != c.given.end())
      {
        for (const size_t i : at->second)
          if (commands[i].output == given->second)
            return i;
      }
      else if (!c.given.empty())
        return std::nullopt; // The build knows what the file imports, so this is inside an #if that is off.
      const std::string target = target_of(c.object);
      const std::set<std::string> flags(c.args.begin(), c.args.end());
      std::optional<size_t> best;
      size_t least = 0;
      for (const size_t i : at->second)
      {
        const Command &m = commands[i];
        if (!target.empty() && target_of(m.object) == target)
          return i;
        // The one that is compiled most alike. The build says nothing about a target that it does not build, such as
        // one with EXCLUDE_FROM_ALL. Clang refuses a module of another language, so those flags count most.
        size_t differences = 0;
        const std::set<std::string> others(m.args.begin(), m.args.end());
        for (const std::string &f : flags)
          differences += others.count(f) ? 0 : weight_of(f);
        for (const std::string &f : others)
          differences += flags.count(f) ? 0 : weight_of(f);
        if (!best || differences < least)
        {
          best = i;
          least = differences;
        }
      }
      return best;
    }

    // Everything that `c` imports, also through others. Two targets can compile the same module, and the one that is
    // nearest to `c` counts. Another one can only come in through an import that is off here.
    auto needs(const Command &c) const -> std::vector<size_t>
    {
      std::vector<size_t> out;
      std::set<std::string> seen = {c.name};
      const auto add = [&](const Command &from) {
        for (const std::string &name : from.imports)
          if (const auto i = find(from, name); i && seen.insert(name).second)
            out.push_back(*i);
      };
      add(c);
      for (size_t i = 0; i < out.size(); ++i)
        add(commands[out[i]]);
      return out;
    }

    auto point(const CommandLineArguments &args, const Command &c) const -> CommandLineArguments
    {
      CommandLineArguments out;
      for (size_t i = 0; i < args.size(); ++i)
      {
        const llvm::StringRef arg = args[i];
        if (arg.starts_with(MODULE_FILE))
        {
          // One that no command here makes, such as a module of an installed library.
          const std::string name = arg.drop_front(MODULE_FILE.size()).split('=').first.str();
          if (!by_name.count(name))
            out.push_back(args[i]);
        }
        else if (arg == "-x" && i + 1 < args.size() && !c.name.empty())
          ++i;
        else if (!is_about_modules(arg))
          out.push_back(args[i]);
      }
      std::vector<std::string> own;
      for (const size_t i : needs(c))
        if (!commands[i].built.empty())
          own.push_back(MODULE_FILE.str() + commands[i].name + "=" + commands[i].built);
      if (!c.name.empty())
        own.insert(own.end(), {"-x", "c++-module"}); // Before the file.
      out.insert(out.begin() + 1, own.begin(), own.end());
      return out;
    }

    auto build(Command &c) -> void
    {
      if (std::exchange(c.tried, true))
        return;
      for (const size_t i : needs(c))
        build(commands[i]);
      CommandLineArguments args = getClangStripOutputAdjuster()(c.args, c.file);
      args = getClangStripDependencyFileAdjuster()(args, c.file);
      llvm::erase(args, "-c");
      args = point(args, c);
      args.insert(args.begin() + 1, extra.begin(), extra.end());
      args = getInsertArgumentAdjuster("-Wno-everything", ArgumentInsertPosition::END)(args, c.file);
      const Kept::Place place = kept ? kept->place_of(c, args) : Kept::Place();
      if (kept)
        c.built = kept->find(place);
      if (!c.built.empty())
        return;
      std::string path = kept ? Kept::start(place) : "";
      const bool keep = !path.empty();
      const llvm::FileRemover remove_new(keep ? path : ""); // Nothing is there any more if it was kept.
      if (!keep)
        path = directory + "/" + std::to_string(&c - commands.data()) + ".pcm";
      const auto started = fs::file_time_type::clock::now();
      args.insert(args.begin() + 1, {"--precompile", "-o", path});
      FileSystemOptions where;
      where.WorkingDir = c.directory;
      disk->setCurrentWorkingDirectory(c.directory);
      const llvm::IntrusiveRefCntPtr<FileManager> files(new FileManager(where, disk));
      std::string said;
      llvm::raw_string_ostream out(said);
      DiagnosticOptions how;
      TextDiagnosticPrinter printer(out, how);
      ToolInvocation run(args, std::make_unique<GenerateModuleInterfaceAction>(), files.get());
      run.setDiagnosticConsumer(&printer);
      if (run.run() && fs::exists(path) && fs::file_size(path) > 0)
      {
        c.built = keep ? kept->keep(place, path, c.directory, started) : path;
        if (c.built.empty())
        {
          // It could not be kept, but it is right for this run.
          c.built = directory + "/" + std::to_string(&c - commands.data()) + ".pcm";
          if (std::error_code failed; !fs::copy_file(path, c.built, failed))
            c.built.clear();
        }
        ++built;
      }
      else
        failures += said + "the validator could not compile the module '" + c.name + "' from " + c.file + "\n";
    }

    auto command_for(llvm::StringRef file, const std::string &dir, const std::string &object) const -> const Command *
    {
      const std::string path = full_path(file.str(), dir);
      const Command *found = nullptr;
      for (const Command &c : commands)
        if (c.file == path && (!found || c.object == full_path(object, dir)))
          found = &c;
      return found;
    }
  };

  Modules::Modules(const CompilationDatabase &all, const std::vector<std::string> &files,
                   std::vector<std::string> extra, llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> disk,
                   const std::string &keep_in)
      : m_state(std::make_unique<State>())
  {
    State &s = *m_state;
    s.extra = std::move(extra);
    s.disk = std::move(disk);
    for (const CompileCommand &from : all.getAllCompileCommands())
    {
      Command c;
      c.directory = from.Directory;
      c.file = full_path(from.Filename, c.directory);
      c.args = from.CommandLine;
      for (size_t i = 0; i < c.args.size(); ++i)
      {
        const llvm::StringRef arg = c.args[i];
        if (arg == "-o" && i + 1 < c.args.size())
          c.object = full_path(c.args[i + 1], c.directory);
        else if (arg.starts_with(MODULE_OUTPUT))
          c.output = full_path(arg.drop_front(MODULE_OUTPUT.size()).str(), c.directory);
        else if (arg.starts_with(MODULE_FILE))
        {
          const auto [name, path] = arg.drop_front(MODULE_FILE.size()).split('=');
          if (!path.empty())
            c.given.emplace(name.str(), full_path(path.str(), c.directory));
        }
      }
      if (const auto text = s.disk->getBufferForFile(c.file))
        read_names((*text)->getBuffer(), c);
      // A header can import as well, and only the build knows that.
      for (const auto &[name, path] : c.given)
        if (name != c.name && !llvm::is_contained(c.imports, name))
          c.imports.push_back(name);
      if (!c.name.empty())
        s.by_name[c.name].push_back(s.commands.size());
      s.commands.push_back(std::move(c));
    }
    if (s.by_name.empty())
      return;

    std::set<std::string> checked;
    for (const std::string &f : files)
      checked.insert(full_path(f, fs::current_path().string()));
    std::set<size_t> needed;
    std::map<std::string, std::string> looked_at;
    std::set<std::string> compilers;
    for (const Command &c : s.commands)
      if (checked.count(c.file))
        for (const size_t i : s.needs(c))
        {
          needed.insert(i);
          compilers.insert(compiler_of(s.commands[i].args));
          const auto given = c.given.find(s.commands[i].name);
          const std::string path = given == c.given.end() ? "" : given->second;
          const auto [at, fresh] = looked_at.try_emplace(path);
          if (fresh)
            at->second = path.empty() ? "the build has none yet that Clang can read" : problem_with(path);
          if (s.why.empty())
            s.why = at->second;
        }
    if (s.why.empty() && !needed.empty() && !llvm::all_of(compilers, has_same_builtins))
      s.why = "the Clang of the build has other builtin functions";
    if (s.why.empty())
      return;

    llvm::SmallString<128> made;
    if (llvm::sys::fs::createUniqueDirectory("auxid-modules", made))
      return;
    s.directory = made.str().str();
    if (!keep_in.empty())
      s.kept.emplace(full_path(keep_in, fs::current_path().string()));
    const auto before = s.disk->getCurrentWorkingDirectory();
    for (const size_t i : needed)
      s.build(s.commands[i]);
    if (before)
      s.disk->setCurrentWorkingDirectory(*before);
  }

  Modules::~Modules()
  {
    if (!m_state->directory.empty())
      llvm::sys::fs::remove_directories(m_state->directory);
  }

  auto Modules::adjust(const CommandLineArguments &args, llvm::StringRef file, const std::string &directory,
                       const std::string &object) const -> CommandLineArguments
  {
    CommandLineArguments out = without_bad_header(args, directory);
    if (m_state->directory.empty())
      return out;
    const Command *c = m_state->command_for(file, directory, object);
    if (!c)
      return out;
    out = m_state->point(out, *c);
    out.insert(out.begin() + 1, "-D__auxid_validator__"); // As in the modules.
    return out;
  }

  auto Modules::failures() const -> const std::string &
  {
    return m_state->failures;
  }

  auto Modules::summary() const -> std::string
  {
    const State &s = *m_state;
    return s.built == 0 ? "" : "modules: the validator compiled " + std::to_string(s.built) + ", because " + s.why;
  }
} // namespace av
