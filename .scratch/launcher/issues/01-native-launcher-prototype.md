# 01: Prototype a launch screen from SDL3's native UI

**What to build:** A throwaway prototype that answers one question: what does SDL3's native UI give a launch screen? Today the choice between single player, hosting and joining a netplay game, and the high-score opt-out, exist only as command-line flags, so a bundle started from the Finder can't reach netplay. This ticket builds no launcher. It shows what a native one would look and feel like, so the next step (native, or drawn in Rodland's own style) can be decided.

SDL 3.4's native UI is message boxes with custom buttons (NSAlert on macOS, a task dialog on Windows, zenity on Linux, with a self-drawn X11 box when zenity is missing), file dialogs and tray menus. It has no native text field, checkbox or radio button. The prototype uses what's native and draws the rest itself, so the boundary is visible:

- It opens the same window the game opens (black, integer-scaled) and parents the message boxes to it, as the game's error messages are.
- A first message box asks how to play: Play, Host, Join, Quit. Return picks Play, Escape picks Quit.
- After Play or Host, a second message box asks whether to keep high scores: Keep, Don't keep. That's the native stand-in for a checkbox.
- After Join, the window shows an address field that SDL draws, in the debug font the stop message uses. You can type or paste into it. Return confirms and Escape goes back to the first box.
- At the end, it prints the equivalent command line to stderr and shows it in an info box (for example `rodland --host --no-hiscores` or `rodland --join [::1]:7777`).

The prototype is a separate executable that links SDL3 only, with no core and no ADF. One mise task builds and runs it. It's clearly marked as throwaway. It takes no port or delay and doesn't remember the last address.

Naming: in the glossary, Join means a player entering the game on fire. For the netplay role, the prototype and the verdict say "joiner". The button's label is one of the things to judge.

Once you've tried it, record below the verdict and the question it settled, and the name of the throwaway branch that holds the prototype (it doesn't go to main).

**Blocked by:** None (can start immediately)

**Status:** done

- [x] One mise task builds and runs the prototype
- [ ] Each path ends in the right command line: Play with Keep, Host with Don't keep, Join with a typed address, Join with a pasted address
- [ ] Escape in the address field goes back to the first box; Quit and closing the window end it without a command line
- [ ] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
- [x] Verdict, and the throwaway branch name, recorded below

## Comments

**2026-12-20, verdict: not worth it.** SDL3's native UI can't carry a launch screen. Message boxes give no dropdown, no checkbox and no text field that checks its input. The drawn address field is a stand-in with none of a real field's editing, and a chain of modal boxes is a poor fit for what is one form. The question is settled: the launcher is drawn, not native. 02 prototypes it in Nuklear. Also considered: Dear ImGui (the most complete, but C++ in the build), webview (an HTML form in a window of its own, with WebKitGTK on Linux), libui-ng (native widgets, but a stale alpha built with Meson), and hand-written widgets (the most code). The path boxes above were left unchecked once the verdict made them moot. No throwaway branch: the prototype was dropped, and 02 reuses its target and mise task.
