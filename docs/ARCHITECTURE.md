# 2Fluff2Die — Architecture & Production Blueprint

*Conceptual plan for a C++ / BGFX / Docker 2.5D action rogue-like starring Bucky the parrot. Systems, data flow and sequencing only — no code.*

## 0. Guiding Principles

- **Simulation and rendering are separate worlds.** The sim runs at a fixed 60 Hz on plain data. BGFX only ever sees an interpolated snapshot of it.
- **Gameplay lives in data.** Frame data, waves, rooms and difficulty modifiers are files, not hard-coded logic.
- **Everything is seeded.** One run seed reproduces every room, which makes bugs reproducible and enables daily-seed runs later.
- **Vertical slice before breadth.** One style, one arena, one duel, one run loop — then multiply.
- **Docker is the build environment of record, not necessarily the play environment.** GPU passthrough is the most fragile part of the stack (see 1.3), so the pipeline must produce binaries you can also run directly on your host.

> Assumptions where your brief left room: the exact identity of the three combat styles, the source of the Rage meter, and Nine Lives as nine cumulative difficulty tiers. Each is flagged where it appears — swap in your own design.

---

## Phase 1 — Environment and Engine Architecture

### 1.1 Container strategy

One multi-stage Dockerfile with three targets:

- **dev** — full toolchain (compiler, CMake, Ninja, ccache, debugger, sanitizers, shader/texture tools). Source is bind-mounted so edits on the host rebuild inside the container. Pairs well with a Dev Containers workflow.
- **ci** — same toolchain, headless. Runs tests and smoke runs using BGFX’s Noop renderer (no GPU needed).
- **runtime** — slim image: game binary, cooked assets, and only the GPU user-space libraries needed to run.

Pin the base image (Ubuntu LTS or Debian stable) by digest so a rebuild next year gives the same toolchain.

### 1.2 Dependency management

| Need | Choice | Why |
| --- | --- | --- |
| Graphics | bgfx + bx + bimg (and the shaderc / texturec / geometryc tools) via a CMake wrapper such as bgfx.cmake, vendored as a git submodule at a pinned commit | These three libraries and the shader compiler must be version-matched; the shader binary format must match the runtime |
| Window, input, gamepad | SDL (2 or 3) | BGFX does not create windows — you hand it a native window handle before init |
| Math | GLM | Header-only, familiar |
| Data files | A JSON library for authoring formats | Cooked into binary at build time |
| Audio | miniaudio or SoLoud | Small, easy to integrate |
| Debug UI | Dear ImGui (BGFX has an integration) | Frame-data viewer, spawn debugger, modifier inspector |
| Tests | doctest or Catch2 | Headless unit tests |

Policy: **one source of truth per dependency.** Submodules for the BGFX family (version-locked), a manifest-based package manager (vcpkg or Conan) with a pinned baseline for everything else. Do not mix systems for the same library.

Caching: build the dependency layer *before* copying your source into the image, so changing game code never rebuilds BGFX.

### 1.3 Hardware-accelerated rendering in the container

| Host | Approach | Caveat |
| --- | --- | --- |
| Linux + Intel/AMD | Pass the /dev/dri device, add the container user to the video and render groups, ship Mesa in the image, share the X11 (or Wayland) socket and display variable | Easiest path; start here if you can |
| Linux + NVIDIA | NVIDIA Container Toolkit; explicitly request the graphics and display capabilities (the default is compute-only) and make sure the Vulkan ICD config is visible | Forgetting the graphics capability is the classic failure |
| Windows 11 + WSL2 | WSLg exposes the GPU through /dev/dxg with Mesa’s D3D12 layer | OpenGL works well; prefer BGFX’s OpenGL backend here |
| macOS | Docker runs a Linux VM with no Metal passthrough | Container = compile and test only; run the built game natively or use software rendering |

Backend policy: prefer Vulkan on Linux, fall back to OpenGL, use Noop in CI. Use Mesa software renderers (llvmpipe/lavapipe) for CI screenshot tests.

**Verification gate (end of Phase 1):** a smoke test that opens a window, clears the screen, and logs the renderer type, GPU name and frame time. If the log says llvmpipe on your dev machine, you have silent software fallback and passthrough is misconfigured. Log this line on every startup forever.

### 1.4 Build pipeline

```
 source + assets (bind mount)
          |
          v
 [CMake configure: presets debug / release / ci]
          |
    +-----+------------------------+
    v                              v
 [Compile C++ (Ninja, ccache)]   [Asset cook]
    |                             - shaderc: per-backend shader binaries
    |                             - texturec: compressed textures, atlases
    |                             - sprite sheets + frame data -> packed tables
    |                             - JSON data -> validated, ID-linked tables
    v                              v
 [Link game + tools] ---------> [Stage: bin/ + cooked/]
          |
          v
 [Unit tests, headless, Noop renderer] --fail--> STOP
          |
          v
 [Smoke run: boot, load room, 600 frames, exit 0] --fail--> STOP
          |
          v
 [Package: runtime image, or archive of binary + cooked/]
```

Pipeline rules:

- **Validate data at cook time, not run time.** A malformed move record should fail the build, not crash a playtest.
- **Hot reload in dev:** watch the cooked folder and reload shaders and frame data without restarting.
- **Debug preset** enables AddressSanitizer and UBSan; **release preset** enables LTO.
- Save files and logs go to a bind-mounted volume so they survive container exit.

### 1.5 Core game loop

```
 INIT
  |- parse config, mount save volume
  |- create window (SDL); pass native handle to BGFX
  |- bgfx init (renderer type, resolution, vsync); create views
  |- load cooked shaders, atlases, frame data
  |- build World: fixed pools, system registry, seed RNG
  |- enter Boot -> Main Menu state
  v
 +------------------------- FRAME LOOP --------------------------+
 | 1 TIMING    dt = now - last; clamp dt (spiral-of-death guard); |
 |             accumulator += dt                                   |
 | 2 EVENTS    pump OS events (quit, resize, focus, device hotplug)|
 | 3 INPUT     sample devices -> action map -> frame-stamped buffer|
 |                                                                 |
 | 4 while accumulator >= STEP (1/60 s):                           |
 |     a. Intent        buffered input / AI -> intents             |
 |     b. State FSMs    advance character states (frame counters)  |
 |     c. Ground physics  X/Z movement, collision, resolution      |
 |     d. Altitude      Y visual jump channel (no collision)       |
 |     e. Combat        overlap, resolve, hit-stop, meters         |
 |     f. Director      triggers, spawns, room flow                |
 |     g. Event flush   audio, VFX, UI, save requests              |
 |     h. snapshot      keep previous + current; accumulator -= STEP|
 |                                                                 |
 | 5 alpha = accumulator / STEP                                    |
 | 6 INTERPOLATE  render pose = lerp(previous, current, alpha)     |
 | 7 RENDER   camera -> view/projection -> sort sprites by ground Z|
 |            -> submit batches -> UI/debug view -> bgfx frame     |
 | 8 END      frame stats, hot-reload check, pending state change  |
 +-----------------------------------------------------------------+
  |
  v
 SHUTDOWN: flush save, release BGFX resources (reverse order), close window
```

Notes: the order of systems inside step 4 is a contract — write it down and never reorder casually. BGFX hands work to its own render thread when you call frame, so keep all BGFX calls on the game thread and never touch BGFX resources from simulation code.

---

## Phase 2 — 2.5D Physics and Spatial Logic

### 2.1 The three-channel spatial model

| Channel | Owner | Who may read it |
| --- | --- | --- |
| **Ground (X, Z)** — position, velocity | Ground Physics | Collision, AI, hit detection, spawning, camera framing, presentation |
| **Altitude (Y)** — visual height only | Altitude Visual system | **Presentation only** (sprite offset, shadow size) |
| **Presentation** — screen position, depth sort | Renderer | Nothing else |

Hard rules that enforce the decoupling:

1. Collision shapes live on the ground plane: circles or capsules for push-boxes, boxes for hit/hurt-boxes. Instead of a 3D volume, each box has a **Z-thickness** (lane tolerance) so attacks hit enemies standing in roughly the same lane.
2. Ground Physics never reads Y. Ever.
3. Jump gameplay effects (dodging low attacks, landing lag, air attacks) are expressed as **state tags** set by the FSM — for example, Airborne — not by comparing heights.
4. A jump is a **timeline**: the FSM starts it, a curve driven by authored apex height and duration produces Y, and ending it emits a Landed event that the FSM consumes. Horizontal velocity is untouched unless you author an air-control scalar.

Why this matters: it removes an entire class of 3D collision edge cases, keeps Duel logic deterministic, and lets artists retune jump feel without touching combat.

### 2.2 Controller flow

```
 Intent (move vector, jump pressed)
   |
   +--> GROUND: target velocity -> accel / friction -> candidate move
   |        -> broadphase (X-sorted sweep or uniform grid)
   |        -> narrowphase (circle / box on X-Z plane)
   |        -> resolve: slide along arena bounds, push actors apart
   |        -> commit (x, z)
   |
   +--> ALTITUDE: jump pressed and grounded tag? -> start timeline
   |        -> y(t) from curve -> on completion: y = 0, emit Landed
   v
 PRESENTATION
   screen_x = f(x)      screen_y = g(z) + h(y)      sort_depth = z
   shadow drawn at ground (x, z), scaled by y
```

Implementation notes (conceptual):

- **Z speed is slower than X speed** by a lane-speed factor — the classic beat-’em-up trick that sells perspective.
- Normalize diagonal input so diagonals are not faster.
- Sub-step movement if speed per tick could exceed an actor’s radius (prevents tunneling).
- Arena bounds are a short list of convex polygons or boxes; the sweep along X is natural because arenas are horizontal.
- Actor counts are small (under about 40), so a simple sort-and-sweep or even brute force is acceptable early. Do not over-engineer broadphase.
- **Depth sort uses ground Z only.** A jumping Bucky must never swap draw order with an enemy beside him.
- Camera: fixed-angle perspective (or orthographic with tilt) looking at billboarded sprites standing in a 3D-looking world.

### 2.3 Memory-efficient wave spawning in horizontal arenas

**Arena anatomy:** a long strip divided into beats. The camera follows the player; at a trigger the camera locks to a fight window, waves run until a clear condition, then the lock releases.

**Data model:**

- *Arena definition* — length, bounds, and an ordered list of Encounters **sorted by X**.
- *Encounter* — trigger (X threshold, prop interaction, timer, or remaining-enemy count), wave list, lock window, clear condition.
- *Wave* — a difficulty-point budget plus composition rules (allowed archetype IDs with cost and per-type caps), spawn point groups, and delay jitter.

**Memory strategy:**

1. **Fixed-capacity pools** allocated at boot for actors, projectiles, VFX and hitboxes, sized from a concurrency budget (for example, 32 live actors). No heap allocation inside the loop: spawn means take a free slot, despawn means return it.
2. **Hot data in struct-of-arrays layout** (positions, velocities, state IDs) for cache-friendly iteration.
3. **Archetypes are shared, immutable data.** An enemy instance stores only mutable deltas: HP, state, frame counter, target.
4. **One cursor through the X-sorted encounter list.** Checking the next trigger is O(1) per tick. Non-X triggers (props) register in a small table keyed by prop ID and fire through events.
5. **Deferred spawn queue.** Waves enqueue spawn tickets (archetype, spawn point, delay). A per-tick spawn cap and a live-actor cap smooth spikes; overflow waits. This is also your reinforcement-pressure tuning knob.
6. **Segment streaming.** Only the current and next beat’s decor and enemy assets are resident; district sprite atlases are shared and drawn instanced.

```
 each sim step:
  player.x >= next_encounter.trigger_x ?  --no--> continue
    | yes
    v
  [Arm encounter] -> lock camera window -> close gates
    v
  [Wave director: budget -> composition -> spawn tickets]
    v
  [Spawn queue drains under live cap] <-----------------+
    v                                                      |
  [Combat] -> wave cleared? --no--------------------------+
    | yes
    v
  more waves? --yes--> breather timer -> next wave
    | no
    v
  [Release lock, award drops, advance cursor]
```

**Environmental triggers** (knock over a trash can, shatter a window, step on a vent) emit a TriggerFired event to the Director. Each trigger has three states — Armed, Fired, Spent — and lives in room-local state only; nothing about it is persisted.

---

## Phase 3 — Combat Systems and Frame Data

### 3.1 Hierarchical state machine

Three layers evaluated every step, highest priority first:

1. **Override layer** — Hit reactions, Knockdown, Rage of the Birbs, cinematic holds.
2. **Style layer** — the active style’s sub-FSM (Brawling, Weaving, or Assassination).
3. **Locomotion layer** — Idle, Walk, Run, Jump (visual only), Dash.

```
 [Neutral / Locomotion] --attack input--> [Style sub-FSM]
        ^                                      |
        | recovery complete                    | style-swap input
        |                                      v   (only inside swap window)
        +-------------------------- [Style Swap]
                                       sets active style, grants swap bonus

 any --(hit, no armor)--> [Hitstun] -> [Knockdown] -> [Wakeup, i-frames] -> Neutral
 any --(Rage ready + input)--> [Rage Entry] -> [Rage Active] -> [Rage Exit] -> Neutral
```

Every attack state is a **frame-counted move** with Startup, Active and Recovery phases plus cancel windows.

**Proposed style identities (adjust to your design):**

- **Brawling** — close range, heavy hits, long hit-stop, hyper-armor on select finishers.
- **Weaving** — evasive and mobile; dodge-cancels, feints, and counter-timing.
- **Assassination** — positional; big bonus damage from behind, on unaware or staggered targets; short, lethal strings.

### 3.2 Style-specific meters

| Style | Fills from | Decays | Payoff |
| --- | --- | --- | --- |
| Brawling | Damage dealt, hits absorbed by armor, combo length | Slowly after a grace period out of combat | Armor budget grows; finisher unlocks |
| Weaving | Perfect dodges (evade inside the window before a hit), dodge-cancelled attacks, sustained movement | Quickly if stationary | Wider dodge window; extra cancel options |
| Assassination | Backstabs, finishers, hits on staggered targets | Slowly | Critical-strike multiplier |

Rules: meters change **only in response to events** (HitConfirmed, Dodged, Backstab, ArmorAbsorbed), never from inside animation code. Style swapping preserves each meter. Values are clamped, and decay begins only after a grace timer.

**Rage of the Birbs meter — two options:**

- *A (recommended):* each style meter that fills completely banks one Rage pip, and the ultimate requires all three pips. This rewards style-switching and gives the three styles a shared purpose.
- *B:* a separate meter filled by a small share of all meter gain. Simpler, but styles feel less connected.

### 3.3 Frame data

**Move record fields:** move ID; owning style; input trigger; Startup / Active / Recovery frame counts; hitbox sets per active frame (shape on the ground plane, offset, Z-thickness); damage; hitstun and blockstun; knockback vector; hit-stop frames (attacker and defender separately); cancel table (from-state or input, frame range, to-state); hyper-armor frame range and armor budget; invulnerability frames; meter gains; properties (launcher, unblockable, wall-bounce, and so on).

**Pipeline:** authored data → cook-time validator (active frames fit inside total length, referenced IDs exist, no overlapping cancels) → packed flat tables indexed by move ID → runtime reads by (move ID, frame index). **No text parsing at runtime.** Advantage on hit/block is computed at cook time and shown in the debug UI.

Tooling to build early: a hitbox/hurtbox overlay, a frame counter, a pause-and-frame-step mode, and hot reload of frame tables. Frame data is the biggest tuning time sink in the project; these tools pay for themselves immediately.

Additional rules: an input buffer of roughly 6 frames, and cancel windows that accept buffered input on the first legal frame.

### 3.4 Hit resolution, hit-stop and hyper-armor

```
 collect active hitboxes
   -> broadphase against hurtboxes (ground plane + Z-thickness)
   -> filter: team, already-hit set for this move instance, invuln tags
   -> priority / trade resolution (both hit on same tick)
   -> defender armor check
   -> apply: damage, stun OR armor absorb, knockback
   -> assign hit-stop, emit meter / VFX / audio events
```

**Hit-stop:** each entity has a frozen-frame counter. While above zero, that entity’s move frame counter, animation and velocity pause — but the simulation and input buffering keep running. Duration comes from move data and may differ for attacker and defender; scale it up for finishers and last hits of a combo. Hit-stop must **not consume active frames**. Reserve *global* hit-stop for Rage activation and boss phase breaks.

**Hyper-armor:** frame ranges during which the attacker cannot be interrupted into hitstun. Rules: it absorbs up to N hits or X damage (the armor budget) before breaking; incoming damage is reduced, not erased; grabs and unblockables ignore it; it flashes visibly; absorbed hits feed the Brawling meter. Armor and invulnerability are **separate flags** — never conflate them.

### 3.5 Syndicate Duel arenas (enclosed 1v1)

Fixed camera, closed bounds, no regular spawns — only boss-created hazards. Tuned like a fighting game.

- **Boss moves use the same frame-data tables** and the same resolution pipeline as Bucky.
- **Boss decision layer:** current phase + distance bands on the X/Z plane + memory of the last few moves → weighted pick from the phase’s move set. Because frame advantage is known, follow-ups can be chosen to be punishable or safe on purpose.
- **Readability rule:** large attacks need a minimum startup (a common guideline is on the order of 18+ frames) with a distinct telegraph.
- **Phases:** HP thresholds swap the move set, triggered with a global hit-stop beat.
- **Anti-cheese:** a poise/stagger meter, damage scaling in long combos, a combo cap, and limited wall-bounces so corner traps cannot loop.

```
 [Intro: lock camera, close arena, name card]
    -> [Fight: player FSM <-> boss FSM, shared hit resolution]
    -> boss HP threshold?  yes -> [Phase break: global hit-stop, new move set]
    -> boss HP = 0?        yes -> [Finisher slow-mo] -> [Neckband reward] -> [Exit markers]
    -> player HP = 0?      yes -> [Run end]
```

### 3.6 Rage of the Birbs

An override-layer state with three parts: **Entry** (global hit-stop flash, brief invulnerability), **Active** (timer-driven; damage and speed multipliers; a replacement moveset; armor on all attacks; style meters frozen), and **Exit** (cooldown; meters partly reset). In Duels, apply a reduced boss-damage multiplier or shorter duration so it cannot trivialize a fight — tuned through the same modifier system as Nine Lives (Phase 4).

---

## Phase 4 — Rogue-lite Meta-Progression and Economy

### 4.1 Run structure and room generation

A **run** is an ordered series of districts (one per feline gang). Each district is a branching graph of rooms that ends in a Syndicate Duel. The run seed derives a district seed, which derives each room seed, so everything is reproducible.

```
 run seed
   -> per district: derive district seed
   -> layout: N layers (for example 6-8), each with 1-3 nodes, linked forward
   -> assign room types from a weighted table PLUS hard rules:
        layer 1 .............. Standard Arena only
        final layer .......... Syndicate Duel (forced)
        layer before Duel .... Black Market offered (guaranteed once per district)
        no two Black Markets in a row; minimum Standards between Duels
   -> assign reward previews and difficulty tags to each node
   -> VALIDATE: every node reachable, all rules satisfied
        fail -> reroll using the next sub-seed (never patch by hand)
   -> store graph in RunState
```

**Room instance creation** (when a node is entered):

- *Standard Arena* — pick an authored arena template by district, difficulty tag and tags; fill encounters with waves from a difficulty-point budget (Phase 2.3).
- *Syndicate Duel* — select the district’s boss ID and its duel arena template; load boss frame data.
- *Black Market* — roll stock from the market table using the room seed, so re-entering never rerolls.

### 4.2 Routing markers and room transitions

A **routing marker** is a small data record: destination node ID, room-type icon, reward preview, risk/difficulty tag, and locked or hidden flags. Markers appear at the exits after a room is cleared; interacting with one starts the transition.

```
 [Load room] -> [Intro] -> [Active: mode systems running]
      ^                          |
      |            cleared / bought / boss defeated
      |                          v
      |                 [Exit Select: markers appear]
      |                          |
      |                  player picks a marker
      |                          v
      +------- [Transition: fade; commit RunState; preload next room;
                unload old room; swap room mode]
```

Each room type is a **room mode** — an interchangeable implementation over the same engine that switches which systems are active:

| Mode | Camera | Systems on | Exit condition |
| --- | --- | --- | --- |
| Standard Arena | Scrolling with fight locks | Director, wave spawning, drops | Final encounter cleared |
| Syndicate Duel | Fixed, enclosed | Boss FSM, full frame-data combat, phase logic | Boss defeated |
| Black Market | Static | Shop UI, Scraps spending; no hostiles | Player leaves |

Transition rules: modes swap **only** during a transition; **RunState is the sole carrier** between rooms (HP, Scraps, upgrades, style and Rage meters); all room-local state (triggers, live enemies, pools) is discarded. Preload the next room’s assets while the player is in Exit Select so the fade is short.

### 4.3 Data architecture: permanent versus session currencies

| Store | Lifetime | Contents |
| --- | --- | --- |
| **MetaProfile** | Permanent, saved to disk | Schema version; **Cat Neckband** balance; unlock flags and upgrade levels bought with Neckbands; highest Nine Lives tier cleared and currently selected tier; lifetime stats; settings and input bindings |
| **RunState** | Session only (memory; optional suspend-save) | Run seed and RNG state; district graph and current node; HP; **Scraps**; run upgrades collected; style and Rage meters; active modifier list |

**Ledger pattern:** during a run, Neckband-eligible events (Duel victories, milestones) are appended to a run ledger — they do not touch the profile directly. At run end (death or victory), the ledger is summarized, Nine Lives reward multipliers are applied, and the result is committed to MetaProfile in **one atomic operation**, guarded by a run-ID token so a crash-and-reload cannot award it twice. **Scraps never enter the profile**; they are zeroed when a new run starts and vanish at run end.

```
 [Hub: spend Neckbands on upgrades] --start run--> [RunState created, Scraps = 0]
    ... in run: Scraps earned and spent (Black Market); ledger accumulates ...
 [Run ends: death or victory]
    -> [Summarize ledger] -> [Apply Nine Lives reward multiplier]
    -> [Atomic commit to MetaProfile] -> [Write save] -> [Hub]
```

**Serialization rules:**

- Versioned schema with a version number in the header; migrations are small chained steps (v1→v2→v3), never a rewrite.
- Checksum on load; on failure, fall back to the backup copy.
- **Atomic writes:** write to a temporary file, flush, then rename over the real save; keep one previous copy.
- Save triggers: run end, any Neckband purchase, settings change, clean quit.
- **Docker:** the save directory must be a bind-mounted or named volume. Otherwise the player’s permanent progress disappears with the container.
- Optional run-suspend save stores RunState plus RNG state and is deleted on load, which discourages save-scumming (a design choice — decide it early).

### 4.4 The Nine Lives difficulty system

Interpretation used here: **nine cumulative post-game tiers**; clearing tier N unlocks N+1, and the player picks a tier at run start. Higher tiers also raise the Neckband reward multiplier.

**Modifier record:** ID; target (a stat or system key); operation (add, percent-add, multiply, override, clamp); value; scope (global, Arena, Duel, Market, or a specific archetype); stacking rule; priority; required tier; reward-multiplier contribution.

```
 chosen tier N (+ optional player mutators)
   -> gather modifier sets for tiers 1..N (cumulative)
   -> validate: conflicts, hard caps, minimum-frame guardrails
   -> apply in fixed order per target:
        1. flat adds
        2. percent adds (summed together)
        3. multipliers (multiplied together)
        4. clamps
        5. overrides (last)
   -> output RESOLVED bundles, immutable, cached at room load
   -> systems read resolved values; nothing recalculates mid-frame
```

What modifiers can touch:

- **Enemy stat blocks** — HP, damage, speed.
- **Wave director** — budgets, live-actor caps, composition weights, spawn cadence.
- **Boss frame data** — applied as an **overlay patch** on top of the base tables at room load: for example shorter recovery, a longer armor window, an extra move unlocked. Base data stays untouched so tiers can be toggled freely.
- **Economy** — Scraps drop rates, Market prices, Neckband yield multiplier.
- **Player constraints** — max HP, meter fill rate, Rage duration.

Guardrails: minimum startup frames for boss moves so difficulty never becomes unreadable; maximum multipliers; a debug panel showing every active modifier and the resulting effective values.

**Storage tip:** save only the tier number and the seed. Re-derive modifiers on load, so balance patches apply to existing runs and save files stay small.

---

## Production Roadmap

Durations are rough solo-developer ranges. For a first game, plan toward the upper end — or beyond.

| Milestone | Goal | Exit criteria | Estimate |
| --- | --- | --- | --- |
| **M0 — Pipeline** (Phase 1) | Container builds; GPU verified; core loop running | Hello-triangle shows a real GPU in the log; CI builds, tests and smoke-runs; a sprite moves on screen | 2–4 weeks |
| **M1 — Gray-box movement** (Phase 2) | X/Z controller, visual jump, one horizontal arena | Bucky moves and jumps with correct depth sorting; one trigger spawns a wave from pools; dummy enemies | 4–6 weeks |
| **M2 — Combat slice** (Phase 3a) | One style, frame-data pipeline, hit-stop | Cooked frame tables; hitbox debug overlay; one enemy archetype that fights back; meter fills | 6–8 weeks |
| **M3 — Duel prototype** (Phase 3b) | One boss, hyper-armor, phases | Fully playable 1v1 with readable telegraphs and a phase break | 4–6 weeks |
| **M4 — Run loop** (Phase 4a) | Room graph, markers, three room modes | A complete run from first room to first Duel, with a Black Market in between | 4–6 weeks |
| **M5 — Meta layer** (Phase 4b) | RunState, MetaProfile, Neckband ledger, hub | Quit and relaunch preserves Neckbands; crash-safe saves tested | 3–4 weeks |
| **M6 — Style breadth** | Remaining two styles, Rage of the Birbs, content passes | All three styles viable; Rage tuned in Arenas and Duels | 8–12 weeks |
| **M7 — Nine Lives and ship** | Modifier pipeline, balance, polish, packaging | Tier 1–9 selectable; full playthrough stable; runtime image or archive produced | 6–8 weeks |

Milestones M0–M5 form your **vertical slice**: if it is fun there, expand. If it is not, fix it there — not in M6.

### Key risks and cut lines

1. **GPU passthrough on your host** — mitigate by validating in M0 and keeping host-run binaries as the fallback.
2. **Scope** — three styles, Rage, Duels and nine difficulty tiers are a lot for a debut. Cut in this order: Nine Lives from 9 tiers to 3; Weaving or Assassination ships later as an unlock; Black Market uses a fixed rotating stock.
3. **Frame-data tuning time** — build the debug overlay and frame-step tools in M2, not later.
4. **Content starvation** — a rogue-lite needs enough arena templates to feel varied; budget authoring time for them explicitly.
5. **Art pipeline** — fix atlas format, animation naming and frame-data linkage before producing bulk sprites.