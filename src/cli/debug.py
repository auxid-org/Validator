# auxid debug: answers one question about one run of a program.
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
# This source code is licensed under the Apache License, Version 2.0, or the MIT License, at your option.
# Copies of both licenses are in the LICENSE-APACHE and LICENSE-MIT files at the root of this project.

# LLDB loads this. AUXID_ASK holds the question, and the answer goes to a file, because LLDB itself prints a lot.
# Every question has a time limit. What cannot be read is left out or named as such, never guessed.

import collections
import json
import os
import time

import lldb

ASK = json.loads(os.environ["AUXID_ASK"])
LIMIT = ASK["seconds"]
START_LIMIT = 40
ROOT = os.path.realpath(ASK["root"])
FOUND, NOTHING, FAILED = 1, 0, 2
FATAL = {"SIGSEGV", "SIGBUS", "SIGILL", "SIGFPE", "SIGABRT", "SIGTRAP", "SIGSYS"}
answer = []


def say(text):
    answer.append(text)


# ---- Showing code and values


def code_of(frame):
    """The address that a frame is at. LLDB keeps frames of the stop before, and has mixed up two functions that use
    the same part of the stack, so the innermost one is looked up again from the registers. After a watched value
    changed, the thread is already at the next instruction, which can belong to the next line."""
    if frame.GetFrameID() == 0:
        after = 1 if frame.GetThread().GetStopReason() == lldb.eStopReasonWatchpoint else 0
        target = frame.GetThread().GetProcess().GetTarget()
        for name in ("rip", "pc", "eip"):
            pc = frame.FindRegister(name)
            if pc.IsValid() and pc.GetValueAsUnsigned():
                a = target.ResolveLoadAddress(pc.GetValueAsUnsigned() - after)
                if a.GetLineEntry().IsValid() and not a.GetBlock().GetContainingInlinedBlock().IsValid():
                    return a
    return None


def place(frame):
    """Where a frame is, if that is code of the project."""
    code = code_of(frame)
    entry = code.GetLineEntry() if code else frame.GetLineEntry()
    path = os.path.realpath(entry.GetFileSpec().fullpath or "")
    # The debug info of the system's C library has paths such as ./nptl/futex.c, which are not below this directory.
    ours = entry.GetLine() and path.startswith(ROOT + os.sep) and os.path.exists(path)
    return (os.path.relpath(path, ROOT), entry.GetLine()) if ours else None


def own(thread):
    return [f for f in thread if place(f)]


def name_of(frame):
    code = code_of(frame)
    name = (code.GetFunction().GetDisplayName() if code else None) or frame.GetDisplayFunctionName() or "?"
    return name.split("(")[0] or name


def value(v, depth=1):
    """What a variable holds, in short. Text and containers as LLDB knows them, and simple classes by their fields."""
    if v.GetType().IsReferenceType():
        v = v.Dereference()
    v = v.GetSyntheticValue() if v.GetSyntheticValue().IsValid() else v
    if v.GetError().Fail():
        return "(cannot be read)"
    text = v.GetSummary() or v.GetValue()
    if text and text.startswith(("error:", "size=error:")):  # A library that this LLDB does not know well.
        return "(cannot be read)"
    if not text:
        n = v.GetNumChildren(7)
        if depth == 0 or n == 0:
            return "{...}" if n else "{}"
        fields = [f"{c.GetName()}={value(c, depth - 1)}" for c in (v.GetChildAtIndex(i) for i in range(min(n, 6)))]
        text = "{" + ", ".join(fields) + (", ..." if n > 6 else "") + "}"
    text = " ".join(text.split())
    return text if len(text) <= 100 else text[:97] + "..."


def show(frame, values=False):
    where = place(frame)
    text = f"{where[0]}:{where[1]} {name_of(frame)}"
    if values:
        # One that is declared further down has no value yet, and what is in its memory means nothing.
        there = [v for v in frame.GetVariables(True, True, False, True)
                 if v.GetName() and v.GetDeclaration().GetLine() <= where[1]]
        if there:
            text += "  [" + ", ".join(f"{v.GetName()}={value(v)}" for v in there[:12]) + "]"
    return text


def say_stack(thread, values, most=8):
    """The frames in code of the project, and what the first of them called, if the thread is in there."""
    frames = own(thread)
    if not frames:
        say(f"    in {name_of(thread.GetFrameAtIndex(0))}, and no line of the project is known. "
            "Is it built with -g, from this project?")
        return
    if frames[0].GetFrameID():
        say(f"    in {name_of(thread.GetFrameAtIndex(frames[0].GetFrameID() - 1))}, called from")
    for f in frames[:most]:
        say("    " + show(f, values))
    if len(frames) > most:
        say(f"    and {len(frames) - most} more")


def say_output():
    with open(ASK["output"], errors="replace") as f:
        lines = f.read().rstrip().splitlines()
    if lines:
        say(f"The end of its output ({len(lines)} lines):" if len(lines) > 20 else "Its output:")
        for line in lines[-20:]:
            say("    " + line[:300])


# ---- Running


class Run:
    def __init__(self, debugger):
        error = lldb.SBError()
        self.process = None
        self.leaving = []  # Breakpoints where the program is about to exit.
        self.status = None
        self.started = False
        self.target = debugger.CreateTarget(ASK["program"], None, None, False, error)
        self.listener = lldb.SBListener("auxid")
        self.until = time.time() + LIMIT
        if not error.Success():
            say(f"cannot read the program: {error}")

    def start(self):
        info = lldb.SBLaunchInfo(ASK["args"])
        info.SetListener(self.listener)
        info.SetWorkingDirectory(os.getcwd())
        info.SetEnvironment(self.target.GetEnvironment(), False)
        info.AddOpenFileAction(0, os.devnull, True, False)
        info.AddOpenFileAction(1, ASK["output"], False, True)
        info.AddDuplicateFileAction(1, 2)
        # LLDB can lose the connection to a program that ends quickly, and the exit status with it.
        self.leaving = [self.target.BreakpointCreateByName(name) for name in ("_exit", "__exit")]
        error = lldb.SBError()
        self.process = self.target.Launch(info, error)
        if not error.Success():
            say(f"cannot start the program: {error}")
        return error.Success()

    def wait(self, until=None):
        """Until it stops for a reason that matters: 'stopped', 'exited', or 'time' if the time is up."""
        event = lldb.SBEvent()
        # Starting a program can take seconds on a busy computer. The limit is for the program, so it counts from there.
        until = (until or self.until) if self.started else time.time() + START_LIMIT
        while time.time() < until:
            if not self.listener.WaitForEvent(1, event) or not lldb.SBProcess.EventIsProcessEvent(event):
                continue
            if lldb.SBProcess.GetRestartedFromEvent(event):
                continue
            state = lldb.SBProcess.GetStateFromEvent(event)
            if state == lldb.eStateRunning and not self.started:
                self.started = True
                until = self.until = time.time() + LIMIT
            if state == lldb.eStateExited:
                return "exited"
            if state not in (lldb.eStateStopped, lldb.eStateCrashed):
                continue
            thread = self.stopped()
            if thread and self.is_leaving(thread):
                status = thread.GetFrameAtIndex(0).FindRegister("arg1")
                if not status.IsValid():
                    status = thread.GetFrameAtIndex(0).FindRegister("rdi")
                if not status.IsValid():
                    status = thread.GetFrameAtIndex(0).FindRegister("x0")
                if status.IsValid():
                    self.status = status.GetValueAsUnsigned() & 0xFF
                return "exited"
            if thread:
                return "stopped"
            self.process.Continue()  # Such as a signal that the program handles itself.
        return "time"

    def stop(self):
        """Stops it, and waits until its threads can be read. LLDB only knows them once the event was taken."""
        event = lldb.SBEvent()
        self.process.Stop()
        end = time.time() + 20
        while time.time() < end:
            if self.process.GetState() == lldb.eStateStopped and any(t.GetNumFrames() for t in self.process):
                return True
            self.listener.WaitForEvent(1, event)
        return False

    def is_leaving(self, thread):
        return thread.GetStopReason() == lldb.eStopReasonBreakpoint and any(
            thread.GetStopReasonDataAtIndex(0) == b.GetID() for b in self.leaving)

    def stopped(self):
        """The thread that is why the process stopped."""
        for t in self.process:
            reason = t.GetStopReason()
            if reason == lldb.eStopReasonSignal:
                name = self.process.GetUnixSignals().GetSignalAsCString(t.GetStopReasonDataAtIndex(0))
                if name in FATAL:
                    return t
            elif reason in (lldb.eStopReasonException, lldb.eStopReasonInstrumentation, lldb.eStopReasonBreakpoint,
                            lldb.eStopReasonWatchpoint):
                return t
        return None

    def ended(self):
        if self.status is not None:
            return f"exited with status {self.status}"
        status = self.process.GetExitStatus()
        text = self.process.GetExitDescription()
        return f"exited with status {status}" + (f" ({text})" if text else "")


# ---- Questions


def why(run):
    how = run.wait()
    if how == "time":
        say(f"it is still running after {LIMIT} s. Ask with a longer --seconds, or ask why it hangs: auxid debug hang")
        say_output()
        return FAILED
    if how == "exited":
        say(f"it did not crash. It {run.ended()}")
        say_output()
        return FOUND if (run.process.GetExitStatus() if run.status is None else run.status) else NOTHING
    thread = run.stopped()
    say(f"it crashed: {thread.GetStopDescription(300)}, in thread {thread.GetIndexID()}")
    say_stack(thread, True)
    say_output()
    return FOUND


def lock_of(run, thread):
    """The lock that a thread waits for, and the thread that holds it, where that can be known: with glibc."""
    for f in list(thread)[:12]:
        if "mutex_lock" not in (f.GetFunctionName() or ""):
            continue
        for name in ("__mutex", "mutex"):
            v = f.FindVariable(name)
            if not v.IsValid() or not v.GetType().IsPointerType():
                continue
            address = v.GetValueAsUnsigned()
            owner = v.Dereference().GetValueForExpressionPath(".__data.__owner")
            if not address or not owner.IsValid():
                continue
            symbol = run.target.ResolveLoadAddress(address).GetSymbol()
            return (symbol.GetName() if symbol.IsValid() else hex(address)), owner.GetValueAsUnsigned()
    return None


def hang(run):
    how = run.wait()
    if how == "exited":
        say(f"it did not hang. It {run.ended()}")
        return NOTHING
    if how == "stopped":
        say("it did not hang. It crashed, so ask: auxid debug why")
        return FAILED
    if not run.stop():
        say("it is still running, and could not be stopped")
        return FAILED
    threads = {t.GetThreadID(): t.GetIndexID() for t in run.process}
    waits = {}
    lines = {}
    for t in run.process:
        lock = lock_of(run, t)
        lines[t.GetIndexID()] = ""
        if lock:
            holder = threads.get(lock[1])
            waits[t.GetIndexID()] = holder
            lines[t.GetIndexID()] = f" waits for the lock '{lock[0]}', " + (
                "which it holds itself" if holder == t.GetIndexID() else f"which thread {holder} holds" if holder
                else "and the thread that locked it is gone" if lock[1] else "which nobody holds now")
    circle = []
    for first in waits:
        seen = [first]
        while waits.get(seen[-1]) and waits[seen[-1]] not in seen:
            seen.append(waits[seen[-1]])
        if waits.get(seen[-1]) == first:
            circle = seen
            break
    if len(circle) == 1:
        say(f"deadlock: thread {circle[0]} waits for itself")
    elif circle:
        say(f"deadlock: threads {', '.join(map(str, sorted(circle)))} wait for each other")
    else:
        say(f"it is still running after {LIMIT} s. This is where every thread is. It may only be slow")
    for t in run.process:
        say(f"thread {t.GetIndexID()}{lines[t.GetIndexID()]}")
        say_stack(t, False, 5)
    return FOUND


def who(run):
    how = run.wait()
    path = ASK["value"]
    if how != "stopped":
        say(f"it never got to {ASK['at']}" + (f". It {run.ended()}" if how == "exited" else f" in {LIMIT} s"))
        return FAILED
    thread = run.stopped()
    if thread.GetStopReason() != lldb.eStopReasonBreakpoint:
        say("it crashed before it got there. Ask: auxid debug why")
        return FAILED
    frame = thread.GetFrameAtIndex(0)
    v = frame.GetValueForVariablePath(path)
    if not v.IsValid() or v.GetError().Fail():
        say(f"there is no '{path}' that can be read at {show(frame)}")
        return FAILED
    if v.GetType().IsReferenceType():
        v = v.Dereference()
    size = v.GetByteSize()
    address = v.GetLoadAddress()
    if address == lldb.LLDB_INVALID_ADDRESS or size not in (1, 2, 4, 8):
        say(f"'{path}' has {size} bytes, and only 1, 2, 4 or 8 that are in memory can be watched. Name a part of it")
        return FAILED

    # On x86-64, a function may use 128 bytes below its stack pointer.
    # If it is a local variable, its memory is used for other things as soon as its function returns.
    home = None
    back = None  # Where that function returns to.
    if frame.GetSP() - 128 <= address < thread.GetFrameAtIndex(thread.GetNumFrames() - 1).GetCFA():
        i = next(i for i, f in enumerate(thread) if address < f.GetCFA())
        home = thread.GetFrameAtIndex(i).GetCFA()
        back = thread.GetFrameAtIndex(i + 1).GetPC()
    where = lldb.SBAddress(address, run.target)
    kind = v.GetType()

    def now():
        return value(run.target.CreateValueFromAddress("now", where, kind))

    run.target.DisableAllBreakpoints()
    for b in run.leaving:
        b.SetEnabled(True)
    if back:
        run.target.BreakpointCreateByAddress(back).SetThreadID(thread.GetThreadID())
    error = lldb.SBError()
    v.Watch(True, False, True, error)
    if not error.Success():
        say(f"cannot watch '{path}': {error}")
        return FAILED
    first = last = now()
    places = collections.OrderedDict()
    while True:
        run.process.Continue()
        how = run.wait()
        if how == "time":
            end = f"the {LIMIT} s were up"
            break
        if how == "exited":
            end = f"the program {run.ended()}"
            break
        t = run.stopped()
        if t.GetStopReason() == lldb.eStopReasonBreakpoint:
            if t.GetFrameAtIndex(0).GetSP() < home:
                continue  # The function has called itself, and only the inner call returned.
            end = "its function returned"
            break
        if t.GetStopReason() != lldb.eStopReasonWatchpoint:
            end = f"the program crashed: {t.GetStopDescription(200)}"
            break
        new = now()
        if new == last:
            continue
        frames = own(t)
        key = tuple(place(f) for f in frames[:3]) or name_of(t.GetFrameAtIndex(0))
        text = " <- ".join(show(f) for f in frames[:3]) or f"in {name_of(t.GetFrameAtIndex(0))}, outside of the project"
        places.setdefault(key, (text, []))[1].append((last, new))
        last = new
    if run.process.GetState() in (lldb.eStateStopped, lldb.eStateCrashed) and now() != last:
        say(f"LLDB missed changes: it last saw {last}, but '{path}' was {now()} when {end}. So there is no answer")
        return FAILED
    n = sum(len(changes) for _, changes in places.values())
    if not n:
        say(f"nothing changed '{path}' after {ASK['at']}. It was {first} until {end}")
        return NOTHING
    say(f"'{path}' was {first} at {ASK['at']}. It changed {n} {'time' if n == 1 else 'times'}, in {len(places)} "
        f"{'place' if len(places) == 1 else 'places'}, until {end}. The rarest first:")
    ordered = sorted(places.values(), key=lambda p: len(p[1]))
    for text, changes in ordered[:20]:
        say(f"  {len(changes)}x {text}")
        say("      " + (f"{changes[0][0]} -> {changes[0][1]}" if len(changes) == 1 else
                        f"first {changes[0][0]} -> {changes[0][1]}, last {changes[-1][0]} -> {changes[-1][1]}"))
    if len(ordered) > 20:
        say(f"  and {len(ordered) - 20} more places")
    return NOTHING


def main(debugger):
    debugger.SetAsync(True)
    run = Run(debugger)
    if not run.target.IsValid():
        return FAILED
    if ASK["ask"] == "who":
        file, line = ASK["at"].rsplit(":", 1)
        point = run.target.BreakpointCreateByLocation(file, int(line))
        if not run.start():
            return FAILED
        if not point.GetNumLocations():
            say(f"there is no code at {ASK['at']}. Is the program built with -g, from this file?")
            return FAILED
        return who(run)
    if not run.start():
        return FAILED
    return {"why": why, "hang": hang}[ASK["ask"]](run)


def __lldb_init_module(_, __):
    # The debugger that loads this has a thread that also reads the program at every stop, to print where it is. The
    # two would work on the same data at once, which gave wrong values and crashed LLDB. A new one has no such thread.
    debugger = lldb.SBDebugger.Create(False)
    code = FAILED
    try:
        code = main(debugger)
    except Exception as e:  # LLDB would only print it, and nobody sees that.
        import traceback
        answer.append("this question could not be answered: " + repr(e))
        answer.append(traceback.format_exc())
    for target in debugger:
        if target.GetProcess().IsValid():
            target.GetProcess().Kill()
    with open(ASK["answer"], "w") as f:
        f.write(f"{code}\n" + "\n".join(answer) + "\n")
