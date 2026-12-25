// auxid: what each rule wants, and how such code is usually fixed.
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// SPDX-License-Identifier: Apache-2.0 OR MIT
// This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
// Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

// For `auxid-validator explain`, and for --agent, which prints it once for each rule that it reports. Every rule has to
// be here, which tests/agent.py checks. Nothing here may suggest AU_TRUSTED as the easy way out.

#include "rules.hpp"

#include <algorithm>
#include <iterator>

namespace av
{
  namespace
  {
    // Sorted by name.
    constexpr Rule RULES[] = {
        {"annotation-mismatch", "Every declaration of a function, and what overrides it, must have the same lifetimes.",
         "Copy the AU_IN marks from the first declaration, or from the base class.", 2},
        {"banned", "Strict has no room for this, because nothing can check it.",
         "Use what the message names. A union becomes std::variant, a cast between pointers becomes std::bit_cast of a "
         "value, a mutable field becomes a non-const function."},
        {"bounds", "Nothing checks this index.",
         "Use a container or std::span, a range-based for, or a constant index inside the array."},
        {"build-mismatch",
         "One program must be built with the same checks everywhere, because the linker keeps only "
         "one copy of an inline function.",
         "Build every file of the program with the same -fsanitize and hardening flags."},
        {"conflicting-borrow",
         "While something is borrowed for changing, nothing else may use it, and what others borrow may not be "
         "changed.",
         "Copy out the value first, or pass two different objects."},
        {"copied-lambda", "Two copies of something that can change the same object would be two ways to change it.",
         "Move it with std::move, or pass it by reference."},
        {"dangling-borrow", "A reference, view or pointer must not be used after what it refers to is gone.",
         "Declare the owner earlier so that it lives longer, or return and store a value instead of a view."},
        {"destroyed-global",
         "When the program ends, globals are destroyed one after the other, across files in any order.",
         "Do not read this global in a destructor. Or define it earlier in the same file, or make it constexpr."},
        {"enum-range", "A value outside the range of an enum without a fixed type is undefined.",
         "Give the enum a type, as in enum class E : int."},
        {"exception",
         "Strict code has no exceptions, because nothing on a line shows that it can end there. An error has to show "
         "in the type of a function.",
         "Return a std::optional, an enum or a class that says what went wrong. To give up, call a function that ends "
         "the "
         "program."},
        {"exception-border", "Strict code is written as if every call came back, so no exception may get through it.",
         "Build everything with -fno-exceptions. If other files need exceptions, build this one with them too and make "
         "its functions and lambdas noexcept, or build it with -fno-exceptions -fno-asynchronous-unwind-tables."},
        {"finite-loops",
         "C++ lets the compiler assume that every loop ends. It may remove one that does not, and what comes after it.",
         "Build the program, and what the validator reads, with -fno-finite-loops.", 1},
        {"hidden-borrow", "A class that holds a borrow must say so, or its users will not know.",
         "Mark the class AU_LIFETIME(a), and the member AU_IN(a)."},
        {"hidden-code", "The validator must see the same code as the compiler, and no place may be hidden from it.",
         "Do not use __auxid_validator__ outside of macros that start with AU_, and write no #line or #pragma that "
         "changes what is checked or built."},
        {"ignored-result", "A [[nodiscard]] result says something that must not be missed, such as an error.",
         "Use it. AU_TRY(f()) hands an error on to the caller. If it really does not matter, write "
         "static_cast<void>(f()) and why."},
        {"init-order", "This may read a global before it has its value.",
         "Make the global constexpr or constinit, or create it inside a function."},
        {"invalidated-borrow",
         "A borrow ends when its owner is changed, moved or cleared, because the owner may free "
         "or move the memory.",
         "Change the owner before you borrow, or after the last use of the borrow. Or keep a copy or an index."},
        {"lean-setup", "Lean could not read what the validator generated, so nothing was proven.",
         "This is not a mistake in your code. Run elan toolchain install with the version in lean-toolchain, "
         "and report it if that does not help."},
        {"lean-stale", "The generated Lean file does not match the code.", "Run auxid-validator emit-lean.", 1},
        {"lifetime-mismatch", "What is returned or stored has to live as long as its AU_IN says.",
         "If the AU_IN is right, borrow from the parameter that it names, or return a value. Only change the AU_IN if "
         "it is wrong, and then on every declaration."},
        {"likely-bug",
         "Clang found this. The code can be safe and still not do what was meant. It can be wrong, so it is a warning.",
         "Ask what the code should do, and fix it if it does not. If it is right, write it in a clearer way. "
         "[[clang::suppress]] on the statement silences names with a dot, such as core.DivideZero."},
        {"link-mismatch", "Something is declared differently in two files of one program, which is undefined.",
         "Keep one declaration in a header, and include it in both files."},
        {"lost-change", "This changes a copy, and nobody reads that copy afterwards, so the change is lost.",
         "To change the original, take a reference: auto &item = items[i], for (auto &x : items), or a parameter "
         "Item &item. If the copy is meant, return or use it. If neither, remove the change."},
        {"lost-flag", "A flag says that something happened, and one way out of the function does not look at it.",
         "Look at the flag before the other condition, or return where it is set."},
        {"maybe-empty",
         "An empty unique_ptr, shared_ptr or function pointer must not be used, and neither may an iterator at end().",
         "Check it right before, as in if (p), and return or handle the other case. An AU_ASSERT is no such check. "
         "If a member is never empty, write AU_INVARIANT(m_p != nullptr) in its class."},
        {"missing-case", "A switch over an enum does nothing for some of its values.",
         "Add a case for each value, with break where nothing is to be done."},
        {"missing-goal",
         "Nothing says what this function should do, so only its code can be checked, and not whether it is right.",
         "Write AU_EXAMPLE(f(2) == 4) or AU_ENSURES(r, r > x) at the start of its body, before anything else. Take "
         "both from the task and not from the code."},
        {"missing-lifetime",
         "A signature or a class must say where a borrow comes from. Callers cannot be checked "
         "until it does.",
         "Write AU_IN(a) on the parameter and on the result that comes from it, or AU_LIFETIME(a) on the class. "
         "AU_IN(self) is the object, and AU_IN(static) is valid for the whole program.",
         2},
        {"missing-mark",
         "This trusted code does not say what its pointer has to be, so Strict code may call it with any.",
         "Take a reference or a std::span. Or write AU_NULL_TERMINATED before text, or "
         "AU_NEEDS_TRUSTED(\"what the caller promises\") before the function."},
        {"missing-return", "Every path must return a value, and a [[noreturn]] function must never return.",
         "Add the missing return, or remove [[noreturn]]."},
        {"mixed-range", "A list that nested calls share does not have what one call adds in one piece.",
         "Collect what belongs together in a list of its own, and add it to the shared one after the loop. Or keep a "
         "list "
         "in each object."},
        {"module", "The validator reads compiled modules. They must be up to date, and keep their lifetimes.",
         "Give the validator the build directory with -p. If compile_commands.json has the module's source, the "
         "validator compiles it "
         "itself. Otherwise build that module again, with -D__auxid_validator__.",
         1},
        {"move-const", "std::move of something const copies it.", "Remove the const, or the std::move."},
        {"move-from-borrow", "Moving out of something borrowed leaves a hole in what somebody else owns.",
         "Give it a new value before the function returns, for example with std::exchange, remove it, for example with "
         "pop_back(), or take it by value."},
        {"mutable-from-shared", "What is const, or lent for reading, may not be changed through it.",
         "Take a non-const reference, or return a new value."},
        {"mutable-global", "Any function and thread can change such a global.",
         "Pass it as a parameter, or make it constexpr."},
        {"narrowing", "A number goes into a smaller type by itself, and may become another number.",
         "Use the larger type, or check the number first and then write static_cast."},
        {"needs-trusted", "The function is only right if its caller keeps a promise that nothing checks.",
         "Call the checked function instead, such as operator[] for get_unchecked."},
        {"not-checked", "The file was not borrow checked, so no errors in it means nothing.",
         "Write AU_PROFILE(strict) at the top, and fix what is found then.", 1},
        {"not-compliant", "The file does not follow the parts of the Rigid C++ contract that are not about borrows.",
         "Fix the places in the notes, such as adding a trailing return type or -fno-rtti."},
        {"not-instantiated", "A template is only checked for the types that it is used with.",
         "Use it in a test that the validator reads."},
        {"not-linked", "Strict code uses something whose definition was not given to the validator.",
         "Check the file that defines it in the same run. Best is to check all files of the program."},
        {"not-send", "What goes to another thread must be safe to use there.",
         "Give the thread its own value, or an Arc. A class with trusted code has to say AU_SEND, if it is true."},
        {"not-sync", "What several threads use at the same time must be safe for that.",
         "Put it in a Mutex, or make it const without pointers that allow writing."},
        {"not-translatable", "Code that is proven has to be translated to Lean, and this cannot be yet.",
         "Use simpler code in the proven function, or move this part out of it."},
        {"profile", "Strict code can only rely on Strict and Trusted files.",
         "Make the other file Strict too, or leave this in a file of the same profile.", 1},
        {"raw-pointer", "Nothing says who owns a raw pointer, or how much it points to.",
         "Use a reference, std::span, std::string_view, or unique_ptr if it owns."},
        {"recursion",
         "Every call uses some of the stack. If the depth depends on the input, a long input ends the program with a "
         "crash.",
         "Pass on a depth, add 1 in each call, and return an error above a constant of at most 10000, as in "
         "if (depth > MAX). Try it with an input that gets there. Or use a loop with a container for what is still to "
         "do."},
        {"runtime",
         "A condition in AU_REQUIRES, AU_ENSURES, AU_EXAMPLE, AU_INVARIANT or AU_ASSERT was false while the tests "
         "ran, or for an input that the validator made up.",
         "For AU_REQUIRES, fix the caller, which the note names. For the others, fix the function. Only change the "
         "condition if it is wrong."},
        {"sanitizer", "A sanitizer found wrong memory use, undefined behavior or a data race while the tests ran.",
         "It is a real mistake, most often in trusted code. Fix the first place that the report names."},
        {"signed-digits", "parse_int() reads \"-0\" as 0, which is not below 0.",
         "If the text may only have digits, use parse_digits(). If -0 is fine, leave it as it is."},
        {"silenced", "This change makes the validator check less than before.",
         "Undo it and fix the code. If it is needed, tell the people who review this why."},
        {"spec",
         "AU_REQUIRES, AU_ENSURES, AU_EXAMPLE and AU_PROVEN go first in a function, and a condition may not change "
         "anything.",
         "Move the statement to the top, or remove the side effect."},
        {"stack-probes",
         "A function with large variables can skip the guard page at the end of the stack, and then change the "
         "variables "
         "of another thread.",
         "Build the program, and what the validator reads, with -fstack-clash-protection. On macOS, use "
         "-Wframe-larger-than=16384 -Werror=frame-larger-than, and keep large buffers in a Vec.",
         1},
        {"string-end",
         "s[s.size()] is the null that ends the string. The library lets it be changed, and then the string has no "
         "end.",
         "Write s.at(i) = c, which stops the program at a wrong index."},
        {"switch-default", "A default hides new values of the enum.", "List every value of the enum."},
        {"trusted-reason", "Trusted code must say why it is right.",
         "Say what makes it safe, not what it does. If you do not know, it is not safe."},
        {"unchecked-arithmetic",
         "Overflow, division by zero and such are undefined unless the program is built to "
         "stop there.",
         "Add the flags from the message to the build of the program itself, not only for the validator.", 1},
        {"unchecked-call", "Strict code cannot rely on a function that nobody checked.",
         "Make the file that defines it Strict, or use a function that is."},
        {"unchecked-global", "Nothing is known about the value of this global.",
         "Declare it in a Strict file, or pass the value as a parameter."},
        {"unhardened", "Strict relies on the standard library to stop at a wrong index or an empty value.",
         "Add the hardening flag from the message to the build of the program itself.", 1},
        {"uninitialized", "This may be read before it has a value.", "Give it a value where it is declared."},
        {"unknown-library", "The validator does not know what this library function does with borrows.",
         "Use a function that it knows, such as an algorithm that takes whole containers, or a range-based for."},
        {"unproven", "An AU_PROVEN function has no proof that holds for this code, and none was found automatically.",
         "If the report names values for which it is wrong, fix the function. Otherwise write or repair the proof in "
         "the "
         ".proof.lean file. Never change the statement to fit the code."},
        {"unsequenced", "C++ does not say which part of this expression runs first.", "Split it into two statements."},
        {"unsupported", "The validator cannot check this part of C++ yet, so Strict does not accept it.",
         "Write it in a simpler way, or move it into a small trusted function."},
        {"use-after-move", "What was moved from has no value that you can rely on.",
         "Use it before the move, give it a new value, or copy instead."},
        {"weak-goal", "What the AU_ENSURES of this function says is also true of wrong results.",
         "Say what the result is, and not only what is true of it: compare it with a slow and simple definition, or "
         "add an AU_EXAMPLE from the task."},
    };
  } // namespace

  auto rules() -> std::span<const Rule>
  {
    return RULES;
  }

  auto find_rule(std::string_view name) -> const Rule *
  {
    const auto it = std::find_if(std::begin(RULES), std::end(RULES), [&](const Rule &r) { return r.name == name; });
    return it == std::end(RULES) ? nullptr : it;
  }
} // namespace av
