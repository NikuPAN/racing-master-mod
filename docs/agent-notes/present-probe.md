---
name: present-probe
description: The [debug] present_probe diagnostic (0.3.1) for the NVIDIA Smooth Motion blink, what each line of its block means, and what each finding would point to
type: reference
---

**Why it exists.** In the owner's game run of 2026-11-15, with NVIDIA Smooth Motion on (driver
frame generation: `NvPresent64.dll` from the driver store, loaded by `nvldumdx.dll`) the hook
saw 120 presents a second against the game's 60, and the panel blinked as a whole while the
game's own HUD stayed steady. Off, steady. Public sources (the RTSS author on guru3d, Dalamud
PRs goatcorp/Dalamud#2849 and #2881, jlrouzies-fr/DLSS5-Feeder#1, NVIDIA's Linux README on
nvpresent) say Smooth Motion may call Present from its own thread(s), possibly concurrently, and
probably wraps the game's swap chain, so the game's own presents may go to a wrapper whose table
the mod did not patch. None of that is verified for this game. 0.3.1 draws only on the thread
that presents the game's swap chain first and passes the same chain's presents from other
threads straight on (`CLAUDE.md`, "The mod draws on one thread only"), logs one plain line when
`NvPresent64.dll` is in the process, and adds this probe to find out what really happens. That
rule stops the mod drawing from a driver thread while the game's thread presents too; it cannot
help if the game's own presents never reach the hook (finding 3 below), because then the driver's
thread is the only one the mod sees.

**Switch:** `[debug]` `present_probe=1` in the per-user `settings.ini` (default off). Off, the
hook does one load of `g_probeOn` per present and nothing else (run 45 checks that nothing is
recorded and nothing is logged). On, the presenting threads record into fixed tables with
interlocked operations only (`src/core/present_probe.cpp`: no allocation, lock, log or file on
those threads); the worker writes the block every 30 s.

**The block** (worker, every 30 s):

1. `present probe, last 30 s: N presents reached the hook (since start: Present a, Present1 b);
   at most K threads inside the hook at once; threads: <id> x<count> (<outcome> n, ...) ... (T in
   all)`: per thread, what the frame work did with its presents, so the line shows which thread
   the mod draws on ("panel drawn") and which it passes on.
2. One `present probe: called from <module>: Present a, Present1 b; <outcome> n ...` line per
   module the call came from (the return address of the hook, resolved to a module by address
   range). Outcomes: panel drawn, game frame without the panel, another swap chain, passed on
   while another thread drew, frame work off, game frame from a thread the mod does not draw on.
   Calls whose return address is in no module (a trampoline or other generated code, a likely way
   for a driver or an overlay to call Present) get their own `called from code in no module` line
   with outcomes; such addresses are remembered by page, so they are not looked up every present.
3. One `present probe: swap chain <pointer>, n presents: its function table is in <module> (the
   table the mod patched | not ...), and its Present entry points into <module>` line per swap
   chain (up to 4).
4. `present probe: flags: none n, DO_NOT_SEQUENCE n, ...; sync interval: 0 xn 1 xn ...`
5. `present probe: the Present the mod passes frames on to is in <module> (Present1 in
   <module>); the patched table's Present entry now points into <module>; game frames n in the
   last 30 s, Windows counted m presents of the game's swap chain` (from
   `IDXGISwapChain::GetLastPresentCount`, read on the frame thread for the game's chain; the
   first block gives the count itself, later blocks the change since the last one).

**What each finding would mean (read with Smooth Motion on, then off):**

1. **K = 2 or more, or two threads with similar counts** (the game's render thread and a
   driver thread): presents from two threads. The mod draws only on the first; the "game frame
   from a thread the mod does not draw on" count shows how many presents went out without the
   panel. If those are the generated frames and the panel is drawn only on every other one, that
   alone may explain the blink. Do **not** fix that by drawing on the other thread's presents:
   the immediate context is not thread-safe, and drawing from a driver thread while the game's
   thread renders changed the game's state in run 45 (before the one-thread rule). The fix would
   have to draw before the frame reaches the driver's layer (finding 3's hook), or the advice
   stays "Smooth Motion off". **If "panel drawn" appears under a caller other than the game's
   executable (for example `NvPresent64.dll`), the mod is drawing from the driver's thread: treat
   that as a crash risk and tell the owner to keep Smooth Motion off until it is solved.**
2. **The original Present (or the patched table's entry) is in NvPresent64.dll**: hook order.
   The driver patched the same table, before or after the mod. "Points into NvPresent64.dll"
   after the mod's patch means the driver re-patched and now calls us (or skips us); the fix is
   about who wraps whom, not about threads.
3. **The game's executable (`g112-Win64-Shipping.exe`) never appears as a caller, or the
   presents the hook saw on the game's swap chain (its "swap chain" line) are about half of
   Windows' present count for it, or a swap chain line says "not the table the mod patched"**:
   wrapper bypass. ("game frames" counts only presents that ran the frame work, so presents
   passed on from another thread are not in it; compare the swap chain line instead.) The game
   presents to a wrapper object whose own table
   the mod never patched; what reaches the hook is the driver presenting the real chain
   underneath (generated and real frames alike). Fix C from the research: hook swap-chain
   creation (`IDXGIFactory::CreateSwapChain*`) and patch the wrapper's table too, so the panel
   is drawn on the game's frame before the driver's layer sees it.
4. **Only one thread, one caller (the game), the mod's table and the original in dxgi.dll,
   and Windows' count equals the hook's**: Smooth Motion inserts its frames below DXGI where
   the mod cannot see them. The panel is drawn on the real frames and the generated ones are
   interpolated from frames with and without it; nothing in the hook can fix that, so the
   advice stays "turn Smooth Motion off for this game" (the log line says so).
5. **Flags other than none / DO_NOT_SEQUENCE, or sync intervals that differ between callers**:
   tells the game's presents from the driver's (for example the driver presenting with
   interval 0 while the game uses 1); useful to pick which presents to draw on.

**Test host:** run 46 turns the probe on with a 2 s block (`RACING_MASTER_MOD_TEST_PROBE_SECONDS`,
test host only) during two-thread presents (the second thread calls Present through a few bytes
of generated code, so its caller is "code in no module") and checks every line above for sane
values, including that the per-thread outcomes show the panel drawn on the first thread and the second
thread's presents passed on;
`RACING_MASTER_MOD_TEST_SMOOTH_MOTION_DLL` points the Smooth Motion check at a DLL the host does
load. The real `NvPresent64.dll` is never copied or loaded here.

**Findings so far.** 2026-11-17, the owner's run of the shuffle build (0.3.2 + shuffle), Smooth
Motion on, probe off. The owner's earlier "it no longer flickers" was wrong: Smooth Motion only
switches on or off after a game restart, so that run had it off. In this run, `NvPresent64.dll` was
loaded at the hook's attach. The first 45 s ran at 61 presents/s on the game's thread. Then, at the
moment the game window went behind another window, a second thread presented the game's swap chain;
the first thread sent none for a second, so the mod moved its drawing there (`moved to another
thread 1 times`). From then on it was 120 presents/s on that thread, and the panel still blinked.
About 3 minutes later there was one more brief second thread and a second move. That points to
finding 3 (the game's own presents no longer reach the hook, and the mod draws from what is likely
NVIDIA's thread), which is the crash-risk case above.

2026-11-18 00:55, the same build with the probe on and Smooth Motion on (the owner saw the panel
blink). Every present that reached the hook was **called from NvPresent64.dll**, from the start:
first on thread A at about 56 a second, about 30 s in on NVIDIA's thread B at 120 a second (the
mod moved there). One swap chain, the table the mod patched, its original Present in dxgi.dll,
Windows' present count equal to the hook's, flags ALLOW_TEARING, sync interval 0. With the
panel open, **every one of thread B's presents had the panel drawn**, and it still blinked. So
the game presents to NVIDIA's wrapper (never seen by the mod), NVIDIA's thread presents the real
chain with real and generated frames, and the panel was drawn on all of them. The blink comes
from the panel drawing on NVIDIA's thread while the game draws on its own thread, both on the
same device's immediate context (finding 1's danger, through the wrapper of finding 3).

**2026-11-18 23:22, the first game run of the fix** (0.4.0 from `fix/smooth-motion`, probe on, Smooth
Motion on; a run at 22:48 the same evening still had the old 0.3.2 DLL in the game folder and says
nothing about the fix). The log shows the fix active: "the panel takes turns with the game" with
Direct3D's lock "was off and is now on" (read on the game's thread, before NVIDIA's thread took
over). As before, every present came from `NvPresent64.dll`: about 60 a second on the game's
thread for the first 27 s, then 115 a second on NVIDIA's thread, one swap chain, never two threads
inside the hook at once, flags ALLOW_TEARING, sync interval 0, Windows' count equal to the hook's.
With the panel open, all 3,778 presents of NVIDIA's thread in the second block had the panel drawn.
**The owner still sees some flickering.** So the collision on the drawing context was not the whole
cause, and the log cannot say what the rest is: it only knows what the mod drew, not what reached
the screen.

What other overlays report (read 2026-11-18, none of it verified for this game): RTSS 7.3.7's
release notes say it fixed "overlay flickering in Direct3D11 applications when Smooth Motion frame
generation is enabled" by switching its hook to Microsoft Detours for any process that loads
`nvpresent64.dll` ("to improve compatibility with hooks installed by Smooth Motion runtime"), and
that it now ignores presents for invisible windows, also for Smooth Motion in Direct3D 11.
DLSS5-Feeder's README says Smooth Motion adds its own D3D11 device and an invisible proxy swap chain
(window class `InvisibleWindowClassNvPresent`). Dalamud (PR 2881, after 2849) builds its ImGui frame
once per game frame on the game's thread and only replays the stored draw data from NVIDIA's
presents; a commenter there still reported trouble on driver 610.62. Read together: NVIDIA's runtime
has hooks of its own around Present, and where an overlay's hook sits relative to them matters.

Proposed then and not built (the owner chose the second fix below instead): a second probe that answers what the log cannot.
Three small squares beside the panel while the probe is on (one drawn on every present, one only
on even presents, one only on odd), so the owner's eyes tell whether every present reaches the
screen with the mod's drawing; and log lines for whether dxgi's Present starts with a jump into
another module (an inline hook below the mod's), which device the swap chain belongs to on each
thread, the lock's state per block, and the gaps between presents. If one parity never shows, the
generated frames are made below the mod's hook and only drawing into the game's own frame (before
NVIDIA's wrapper) can cure it.

**The second fix (2026-11-19, the owner's choice "go straight to the big fix"; built, not yet in
the game).** The owner described what was left as a constant fine shimmer, the whole panel
slightly see-through and never fully gone: the look of a panel that is on only some of the frames
that reach the screen. `NvPresent64.dll` on disk (driver r621_20) carries the names
`NVP_CreateSwapchain_D3D11`, `NVP_Swapchain`, `HiddenBackbuffer_`, `NVP_Pacer`, a statically linked
Detours, "Creating passthrough swapchain" and a message about Streamline "intercepting NvPresent's
D3D11 DXGI flow on factory". Read with the game logs: the game is handed NVIDIA's stand-in with
hidden back buffers, and NVIDIA's pacer shows the real swap chain. So the mod now:

1. watches swap chains as they are made, from its start (`src/core/creation_watch`: two entries of
   DXGI's factory table), and writes one `watch:` line per swap chain: window, who asked, device,
   and whether the object handed back is Windows' own or another program's layer;
2. attaches the frame hook to a layer's own function table at that moment, so the game's presents
   (on its render thread, before the layer has the frame) run the frame work and the panel is in
   the game's own frame, as the game's interface is (which the owner saw holding steady);
3. passes the layer's presents at DXGI's table straight on while frames arrive that way, and
   takes no turns there.

**What the next game log must show** (Smooth Motion on, `present_probe=1` still set):

- `watch: swap chain ... made for window ... (class "UnrealWindow"...) at the request of
  g112-Win64-Shipping.exe ...: the object handed back is another program's layer (its function
  table is in NvPresent64.dll)`, then `watch: the mod attached to that layer`, then within a few
  seconds `the game's own frames reach the mod through another program's layer`. In the probe
  block: the game's thread with "panel drawn", NVIDIA's thread with "shown by the layer below",
  and a caller line for `g112-Win64-Shipping.exe`. **That is the fix working; ask the owner
  whether the shimmer is gone.** The Smooth Motion line only says the mod attached; the "own
  frames reach the mod" line is the proof that frames really come that way.
- The game's `watch:` line says **"at the request of NvPresent64.dll ... Windows' own"** and there
  is no layer line: NVIDIA sits outside the mod's watch (it changed the factory's table after the
  mod, or hands the game a factory of its own), so the mod only sees NVIDIA making the real swap
  chain. The panel then behaves as in the first fix. Next step: find the stand-in another way
  (the call that reaches the hook on the game's thread in the first seconds comes from inside the
  stand-in's Present; its function table could be found from there), or watch one level higher.
- **No `watch:` line for the game's window at all**: the game made its swap chain through a path
  the watch does not cover. Check which (the two entries are CreateSwapChain and
  CreateSwapChainForHwnd).
- Attached, but no "own frames reach the mod" line and the probe shows "panel drawn" on NVIDIA's
  thread: the stand-in's presents did not qualify (its `GetDesc` or window), and the mod fell back
  after 2 s. Read the probe's swap chain lines.

**Finding the stand-in in memory (2026-12-05, the owner's choice; step 1 built, log only).** Every game run since the second fix
(the hud build's `display=frame` runs of 2026-12-04 and 2026-12-05 included) logged the second case above: `watch: swap chain ...
made for window ... (class "UnrealWindow" ...) at the request of NvPresent64.dll ...: Windows' own`, and no layer line. NVIDIA
sits on top of the watch, so the mod sees only the real swap chain being made and never the stand-in. The meters were drawn into
every frame the hook saw (3600 of 3600 in 30 s) and still blinked now and then: NVIDIA's generated frames are made from game frames
the mod never drew on. The owner suggested drawing before Smooth Motion takes the frame; offered "find it in memory" (recommended),
"hook the game's imports" or "leave it", the owner chose **"find it in memory, then work out a solution"**, Smooth Motion before the
A80 cockpit-dial hunt. This lifts, for this case, the rule in `CLAUDE.md` against attaching to a layer found by searching memory;
the attaching itself is designed only after the search has been seen in the game.

Step 1, `src/core/layer_search.*` (hud build, `display=frame`): 3 s after the Smooth Motion line says the layer was not seen, once
the hook is bound and frames arrive, the worker reads the process's own private read-write memory (below-normal priority; write-
combined and uncached regions skipped; 20 s and 24 GB limits) for the address of the bound swap chain (the real one NVIDIA presents),
and for each place looks back up to 0x400 bytes for a word pointing at a function table of the module that asked for that swap
chain (`CreationWatchMakerOf`: NvPresent64.dll in the game). Each such object is logged with where it holds the swap chain, its
table, how many table entries in a row are that module's code (a swap chain has 18, a swap chain 1 has 29), its Present and Present1,
and how many other places hold the object's address (the game's renderer holds the one it presents to). Other places are logged with
the nearest function table before them. Nothing is written and no code of the layer is called. Run 56f puts the host's stand-in on
top of the watch (`RACING_MASTER_MOD_TEST_LAYER=hidden`) and checks that the search names it.

**What the next game log should show** (Smooth Motion on, `display=frame`): `layer search: read ... MB ...` and one or more
`layer search: candidate` lines with tables in NvPresent64.dll. A candidate with 29 or more entries in its code, Present and Present1
in NvPresent64.dll and a few references is the stand-in; step 2 is then to hand it to `PresentHookAdoptLayer` (the existing layer
path), after a design the owner agrees. No candidate: the stand-in keeps the real swap chain elsewhere; the "another place" lines say
where to look next.

**The game run of 2026-12-05, 14:59-15:04:** the search read 1989 MB in 469 ms, in the menus, without trouble. One clear
candidate: object at +0x28 of the real swap chain's address, table `NvPresent64.dll+0x1F26E8` with 64 entries in a row in its
code, entry 8 at `+0x12AE0`, entry 22 at `+0x12ED0`, held by 9 other places (two more candidates with 6 and 5 code entries; the
other places holding the swap chain are inside d3d11.dll objects). The owner saw the whole gauge gone for about a second once:
the 30 s line shows 118 presents "from a second thread", one second of frames at that rate; NVIDIA presented from another
thread and the frame hook waits `kFrameThreadQuietMs` (1 s) before following.

**Step 2 tried and reverted (commits cae6df6 and dfaf501, 2026-12-05).** With the owner's agreement the hud worker checked the
candidate before attaching: QueryInterface for IDXGISwapChain through the candidate's own table, then GetDesc. In the game this
**crashed the game three times out of three**, a few seconds after the line `candidate 1 not attached: it does not answer as a
swap chain` (the game's log just stops; no crash report). So the candidate's entry 0 is not QueryInterface: the address found is
not a COM interface pointer of a swap chain, and calling its entries as if it were did harm to NVIDIA's object (what exactly
is a guess). The test host's stand-in is a plain IDXGISwapChain, so run 56f could not catch this. **Never call an entry of an
object found in memory**, not even to confirm it; and do not patch its table on the strength of the counts above either: entry
8 of that table is not known to be Present. What it would take to go on (not decided): read NvPresent64.dll on disk (read only)
to learn which object and which table the game is really handed, or give up attaching and keep the frames NVIDIA shows.
The owner chose (2026-12-05) to stop there: fix the one-second gap and release.

**The recordings of 2026-12-13 (hud 0.6.0 with the blue bar, `display=frame`, Smooth Motion on).** The owner recorded two races with
Xbox Game Bar (`%USERPROFILE%\Videos\Captures`, 2560x1372, about 60 frames a second of the game's 120; 118 s and 78 s). Measured with
ffmpeg (from the `imageio_ffmpeg` Python package) and a script that crops the gauge (640x640 at 1920,732 for the bottom-right corner,
scaled to 320) and scores each frame by the share of the gauge's fixed white print (numbers, labels, rim; pixels white in 70 % of the
frames within +-60) still white, per zone (tyres, each half of the dial, G meter). Findings: **the whole gauge goes in one frame, every
zone at once, never part of it**; counted only where a neighbouring frame has the gauge (long low runs were checked by eye and are the
score's own mistakes): 94 frames in 118 s (about one every 1.3 s) and 23 in 78 s (one every 3.4 s), most single, some stretches every
other frame. In the frames without the gauge **the road differs from the frames either side** (lane lines in other places), so they
are pictures the mod never drew on (or that were written after the mod drew), not the mod's frames with the gauge rubbed out. The
mod's own log for the same run shows every frame through the hook drawn (about 3600 of 3600 in each 30 s while driving; once 6
passed on from a second thread). NVIDIA's Linux driver documentation on Smooth Motion (README, "NVIDIA Smooth Motion", driver
595.58.03): "The layer presents from an asynchronous compute queue which can cause issues with third party overlays" (there,
`NVPRESENT_QUEUE_FAMILY=1` makes it present from a graphics queue; no such switch is documented for Windows). What is a guess: that
the Windows layer also finishes or presents its in-between frames on a queue the mod's Direct3D 11 drawing is not ordered with.
What it means: drawing at the very last step (DXGI's Present, where the mod draws today) cannot be made reliable from the mod's side;
the cure that fits is drawing into the game's own frame before NVIDIA takes it, so the in-between frames are made from frames that
already hold the meters.

**The d3d11 probe (2026-12-13, branch `meters/before-smooth-motion`, 0.7.1 step 1; the owner's choice "Draw before Smooth Motion").**
After the recordings above, the owner chose to draw the meters into the game's own frame before NVIDIA's layer takes it. Where the
layer takes it cannot be guessed, so step 1 is a log-only probe, `[debug] d3d11_probe=1` (`src/core/d3d11_probe.h`), hud build with
`display=frame` only. It starts with the layer search (Smooth Motion seen, no layer attached, more than 60 frames) and switches eleven
entries of Direct3D 11's immediate context function table (Microsoft's code: Draw, OMSetRenderTargets, Dispatch, the copies,
ResolveSubresource, Flush, Flush1, the fence Signal and Wait) through `PatchSlot`. Every call goes on unchanged. Calls from the game's
program are skipped with one comparison; every other caller (NvPresent64.dll above all, other overlays, the mod's own drawing apart
from its draws) is recorded with interlocked counts: per thread and method, per call site (return address, shown as module+offset),
textures with their description and how often each was read, written or bound as the render target, and a list of the latest calls
with the presents the frame hook sees as markers. A block of `d3d11 probe:` lines every 30 s; the list of calls only in the first six (twelve since round 2).

**What the test host taught about d3d11 (run 56g, 2026-12-13; verified there, not yet in the game):**
- The immediate context's function table is **not** one table in d3d11.dll: it sits inside the context object (the object's first
  pointer points 8 bytes further into itself; the log says "in no module"), and its entries point into d3d11.dll.
- **d3d11 rewrites that table** at every `SwapDeviceContextState` (the meters' frame drawer swaps twice a frame; 8 of the 11 entries
  change, to another set of d3d11 functions while the mod's state is in, and back) **and at every DXGI present** (counted: about 8
  entries put back per present, none between the end of the frame work and the present call). A hook in that table therefore lasts
  only until the next present or state swap.
- So the probe watches the entries again, without a log line, right after the drawer swaps the game's state back
  (`D3dProbeRewatch` in `frame_draw.cpp`) and when each present comes back on the presenting thread (`D3dProbeNotePresent(2)`),
  plus a once-a-second look from the worker for a new table. With that, run 56g sees all 515 of the stand-in layer's copies (the
  hidden game buffer, 2558x1360 format 24, into the real buffer 0) on the layer's thread, each followed by its present. The
  meters' own draws are not seen (they run while the other set of entries is in).
- The first block's counts line says how many entries were put back at each point; in the game it tells whether something other
  than presents and the drawer's swaps rewrites the table.

**What the owner's game log should show** (`[debug] d3d11_probe=1`, `display=frame`, Smooth Motion on, one race): the install lines
(where the table is, what each entry was), then per block: which threads of NvPresent64.dll call what (copies, flushes, fence
signals and waits, dispatches), which textures (the game's frame should be one of the size of the swap chain, read by a copy or as a
shader input), and in the list of calls the order of NVIDIA's work against the presents. What each finding would mean for step 2:
- A copy of the game's frame by NVIDIA on the immediate context (as the stand-in does): draw the meters into that texture just
  before the copy, from the copy's hook. The hook would need the same re-watching after every present and state swap.
- Only fence signals, flushes or nothing of the copies (NVIDIA reads the game's texture from its own Direct3D 12 queue through a
  shared handle): drawing has to happen on the game's thread before the game hands its frame over, which the d3d11 hooks cannot
  see; the next probe would look at the game thread's last OMSetRenderTargets before NVIDIA's signal.
- Faults or a STOPPED line: the probe switched itself off; read the module and offset, change nothing else.

**Cost:** off, two loads per present and one per drawer frame. On, every context call pays one address comparison; recorded calls
take a few table lookups; each present and each drawer frame re-patches about 8 entries (two `VirtualProtect` calls each).

**The game run of 2026-12-13, 19:53-19:58 (hud 0.7.0 + the probe, `display=frame`, Smooth Motion on; the owner: "can still see the
flickering").** Verified from `mod.log`:
- The probe ran without a fault: one function table, 11 of 11 entries watched. The meters were drawn into **3598 of 3598** presents
  in the 30 s of racing (none skipped, none failed), so the blink is not a frame the mod left out: something replaces the meters
  after they are drawn, or shows a picture they were never drawn into.
- Every present came from one NvPresent64.dll thread at a time (41980 in the menus, 44920 from the race's loading on), two per game
  frame about 1.7 ms apart, then about 13-16 ms until the next pair. Between them NVIDIA called only **Wait** (once per pair, before
  the first present), **Signal** (five per pair) and **Flush** (two per pair) on the game's immediate context, from three call sites
  (`NvPresent64.dll+0x40991` Wait, `+0x4085B` Signal, `+0x47AAE` Flush). Order per pair: Wait, Signal, Flush, Present | Signal, Signal,
  Flush, Signal, Present | Signal. **NVIDIA never bound a render target** on that context (OMSetRenderTargets stayed watched all
  along). The second present of a pair has no Wait before it.
- **The probe was blind to copies and draws:** 6 entries (Draw, Dispatch, both CopySubresourceRegion, CopyResource,
  ResolveSubresource) were found put back at every present's arrival, i.e. d3d11 rewrote them between the re-watch after one present
  and the next present. The five others (OMSetRenderTargets, Flush, Flush1, Signal, Wait) stayed. So a copy by NVIDIA on the immediate
  context can not be ruled out from this run. Signal and CopySubresourceRegion1 also switched once to another d3d11 function
  (`+0x1C2250`, `+0x1A7E00`: likely the variants with Direct3D's lock, which the meters switch on).
- NVIDIA made three swap chains: the game window's (bound), one for a hidden 184x161 `InvisibleWindowClassNvPresent` window on
  another device, and one with `CreateSwapChain` on a third device. So NVIDIA has a device of its own; the fences are how the two
  devices hand work to each other.

Guess (not verified): NVIDIA works out the in-between frame on its own device and writes it into the swap chain's buffer there,
ordered only by fences; the meters' draw on the game's context before the second present is not ordered after that write, so now
and then NVIDIA's picture lands on top of the meters.

**Round 2 of the probe (2026-12-13, same branch, log only):** to see what the first run could not. (1) The entries are watched
again inside the five hooks d3d11 leaves in place, before and after the original call (`RewatchAround`), **on the presenting
thread only** (the drawer's thread: a re-watch from another thread could fall between the drawer's two state swaps, when d3d11 has
other functions in the table, and a hook already under way there would call the wrong one), and a block line counts
which call found them put back ("before / after the call"): it says what rewrites them and keeps the copies watched between
NVIDIA's waits and signals. (2) Signal and Wait record their fence (by number, `fence N` lines) and value. (3) The game's own
OMSetRenderTargets are counted by thread (is NVIDIA's presenting thread the game's render thread?), and a render target of the swap
chain's size that the game binds is given a texture slot; every listed call names the last one (`game N`), and each texture line
says how often the game bound it. That texture is the candidate for the game's frame as handed to NVIDIA. The list of calls is now
in the first twelve blocks. What step 2 then does: if NVIDIA copies on the game's context, draw before the copy; if it reads the
game's full-size texture after a Signal, draw into that texture just before that Signal (from the Signal hook, taking turns under
Direct3D's lock), so both the real and the in-between frames are made from a frame that holds the meters. Cost on: the game's own
OMSetRenderTargets now pays a thread lookup, one table look and, for an unknown target, one `GetDesc`.

**The game run of round 2, 2026-12-13 20:23-20:27 (Lamborghini Miura, same settings).** Verified from `mod.log`, no fault:
- **d3d11's own Signal, Wait and Flush put the six copy and draw entries back** (the counts: about six entries after every Signal and
  Wait call, and before every Flush and Signal), which is why round 1 was blind. Watched again around every one of NVIDIA's calls,
  there is still **not one copy, draw, dispatch or render target bind by NVIDIA** on that context.
- **The game itself never called OMSetRenderTargets on this context** (no thread line has "the game's own OMSetRenderTargets", no
  full-size game target). So the device of the swap chain the mod draws into (NVIDIA's real swap chain) is **NVIDIA's own Direct3D 11
  device, not the game's**: the game renders on another device, which the mod never sees (its presents go to NVIDIA's layer, which sits
  above the creation watch; attaching to the layer crashed, see above).
- Five fences, the same pattern for every game frame n (fence A alternates between fence 0 and fence 4 from frame to frame):
  Wait(A, odd) -> Signal(1, n) -> Flush -> Present -> Signal(2) -> Signal(3, n) -> Flush -> Signal(A, even) -> Present -> Signal(2).
  Fence A goes back and forth (d3d11 waits for an odd value someone else signals, then signals the next even one): a hand-over of a
  shared texture between two devices, two of them in turn. Fence 2 counts presents.
- The meters were drawn into 3598 of 3598 presents in the 30 s of racing, as in round 1.

**What this means (the reasoning, not verified):** "draw before Smooth Motion" cannot be done within the rules. The game's frame
exists only on the game's device, and NVIDIA hands it to its own device through shared textures and fences. Reaching the game's
device would take hooking the game's device creation or calling into objects found in memory, which is what crashed on 2026-12-05.
What the mod can reach is NVIDIA's device, where it already draws into every present. Guess for the blink: the pictures NVIDIA
presents are written outside this context, and the second present of each pair has no Wait before it, so a write can land on top
of the meters. A further log-only round could test that: read each fence's completed value (`ID3D11Fence::GetCompletedValue` on the
fences NVIDIA passes in its own calls) at each present, before and after the meters are drawn. If the guess holds, the fix would be
one GPU-side Wait for the right fence value before drawing. A wrong value there would stall the GPU and end the game, so the value
must come from a log first.

**Round 3 of the probe (2026-12-13, the owner's choice "test the cover-up guess"; log only).** At each present on the presenting
thread the probe reads every fence's completed value (`GetCompletedValue`; the fences NVIDIA passes to Signal and Wait are kept with
a reference taken in that call) at three points: before the meters are drawn, after them, and when the present came back. It
compares each with the value d3d11 was last asked to signal or wait for, and counts "behind" and "ahead" separately for the first
and the second present of a pair (a present after a Wait is the first). It also makes a fence of its own on that device and signals it
on the context right after the meters are drawn, so the next present shows whether the graphics card had finished them. Per block (each
block counts only its own 30 s, since the owner sees the blink most at the start of a race): one line per point and position
with the counts per fence, a line of the most frequent patterns (each fence equal, behind or ahead), and in the first twelve blocks the last 48 samples ("completed minus
asked" per fence). What to look for: a fence NVIDIA's side signals (ahead of what d3d11 asked) that is sometimes still behind at the
second present, about as often as the blink (one in 150 to 400 presents), points at the write that covers the meters, and at the
value a GPU-side Wait before drawing would need.

**The game runs of round 3, 2026-12-13 from 21:15 (same settings, four races; the owner recorded the first and the fourth).**
Verified from `mod.log`, no fault: the meters were drawn into every present (3600 of 3600 per 30 s, 120 a second); the probe's
own fence, signalled right after the meters, was never behind at the next present, so the graphics card finished the meters' drawing
in time every frame; reading the car cost 0.004 ms on average (4.1 ms once); the 50 ms move to a new presenting thread happened once in
the session (6 frames without meters). NVIDIA's fences follow one of two patterns per game frame n. Until 21:22 (thread 30344):
Wait(fA, odd) → Signal(f1, n) → Flush → Present → Signal(f2) → Signal(f3, n) → Flush → Signal(fA, even) → Present → Signal(f2), with
fA switching between two of the five fences. From 21:22 (thread 29268): the same without any Wait, presents 5 to 7 ms apart.

**The recordings, measured frame by frame** (`blinks.py` in the session's scratchpad: a frame counts when the whole gauge is gone
while its neighbours show it; 2560x1372, 59.5 fps):

| Recording | Build | Frames | Frames with the whole gauge missing |
|---|---|---|---|
| 15:38 (hud 0.7.0, no probe) | 0.7.0 | 7031 | 114 |
| 15:54 (hud 0.7.0, no probe) | 0.7.0 | 4651 | 47 |
| 21:20, first race (round 3) | probe on | 5200 | 0 |
| 21:23, fourth race (round 3) | probe on | 4561 | 2 (one blink, at 66.9 s) |

The owner saw more flicker in the fourth race than in the first; the recording shows one blink there. Low readings in the first 10 s
of the fourth race were the G meter's area only (the measuring, not a blink). The drawing itself was reviewed on the owner's
question ("our drawing bug, the 40 ms delay, or high CPU, GPU or memory use"): no drawing fault found, nothing waits on the frame
thread, and the numbers above leave no room for a late draw.

**The candidate fix (built 2026-12-13, a guess with strong evidence):** the only thing round 3 changed on the drawing path was a fence
signal on the presenting context right after the meters. Why that would matter (reasoning, not verified): d3d11 hands its queued work to the graphics card at a
Signal (the probe saw it rebuild the context's table there, as at a flush), so the meters reach the card in order before NVIDIA's
next present instead of whenever d3d11 decides. `frame_draw::RenderSwapped` now does the same while
it takes turns with the game (Smooth Motion seen): a fence of the mod's own on the presenting device (`ID3D11Device5::CreateFence`,
made with the device objects, released with them), `ID3D11DeviceContext4::Signal` with a rising value, still inside Direct3D's lock.
Nothing waits on it. `[debug] signal_after_draw=0` turns it off (one log line) for an A/B recording; the default is on. The take-turns
log line ends with "; a fence of the mod's own is signalled after each drawing" while it is on (run 46 checks that). The d3d11 probe
passes the mod's own signals through without recording them. **What confirms it:** a recorded race with the probe off and the default
shows no whole-gauge blinks (or about as few as round 3); a race with `signal_after_draw=0` shows them again (tens per minute).

**The one-second gap, fixed (2026-12-05):** once the Smooth Motion check has seen NvPresent64.dll it calls
`PresentHookQuickThreadMoves`, and the frames then follow a new presenting thread after 50 ms without frames from the old one
(`kFrameThreadQuickMs`) instead of a second. Safe for the same reason the drawing on NVIDIA's thread is: with Smooth Motion seen,
the meters and the panel take turns with the game under Direct3D's own lock. Without Smooth Motion the second stays. The host's
concurrent script measures the move (K7): within 400 ms in run 46 (Smooth Motion stand-in), at least 600 ms in run 45 (about a second; the host measures from its last return from Present). In run 46 the host's own thread, slowed by the device's lock, then loses the frames to the second thread now and then during the overlap (both threads present flat out there, which NVIDIA did only twice in a whole game session), so K1's one-thread checks apply to run 45 only; the state checks (K1, K6, P1) stay in both.

**The first fix (branch `fix/smooth-motion`, the owner's choice "take turns"; still the fallback when no layer is seen):** when the worker sees
`NvPresent64.dll`, the panel switches Direct3D's own lock on for the device (`ID3D11Multithread`)
and holds it from its first state swap until the game's state is back (`TakeTurnsWithGame` in
`overlay.cpp`; `FrameRefs::lock`, left by `ReleaseFrameRefs` after a fault). Dalamud does the same
for Smooth Motion (goatcorp/Dalamud#2849). The test host's K6 (run 46) reproduces the owner's
case: the host thread keeps setting and reading its state without presenting while the mod draws
on the second thread; before the fix 9,379 of its readings saw the panel's state in 2 s, after it
0 of 2.37 million. In the game (2026-11-18 23:22) the owner still saw some flickering with the fix active (above). If it is NVIDIA's own work,
NVIDIA's own GPU work is covering it and the next step is drawing before NVIDIA's layer (find the
wrapper; much harder). The owner's `settings.ini` has `[debug] present_probe=1` for these runs
(backup from before: `%TEMP%\rmm-settings-before-probe.ini`); remove it once the fix is confirmed.

**How to apply:** ask the owner for `mod.log` from a run with Smooth Motion on and
`present_probe=1`, read the block against the list above, and decide the fix from the finding.
Keep the probe off by default and its frame-thread side free of allocation, locks and logging.
