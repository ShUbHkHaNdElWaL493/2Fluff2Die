# 2Fluff2Die — Architecture & Production Blueprint

*Conceptual plan for a C++ / SDL3 (SDL_GPU) / CMake 2.5D action rogue-like starring Bucky the parrot. Systems, data flow and sequencing only — no code.*

## 0. Guiding Principles

- **Simulation and rendering are separate worlds.** The sim runs at a fixed 60 Hz on plain data. The renderer only ever sees an interpolated snapshot of it.
- **Gameplay lives in data.** Frame data, waves, rooms and difficulty modifiers are files, not hard-coded logic.
- **Everything is seeded.** One run seed reproduces every room, which makes bugs reproducible and enables daily-seed runs later.
- **Vertical slice before breadth.** One style, one arena, one duel, one run loop — then multiply.
- **Native on every OS; CI on GitHub Actions.** One CMake project builds natively on Linux, Windows and macOS. Every push runs the tests and the linters on Linux and Windows (`.github/workflows/ci.yaml`).
- **Layers are enforced, not hoped for.** Every system is its own library with declared dependencies, and the build fails on an include that crosses a layer (see Engine structure).
- **Cross-platform from day one.** Targets: Linux and Windows (primary), macOS (bonus). The renderer uses SDL3's GPU API with its Vulkan backend on every OS (macOS later through MoltenVK).

> GAMEPLAY.md is the source of truth for design (style identities, meters, Rage, Nine Lives, room types). Open assumption: the source of the Rage meter (3.2).

---

## Engine Structure

### Module layering

Each engine system is a folder pair (`include/<module>/`, `src/<module>/`) built as its own static library (`f2d_<module>`, declared with `f2d_add_module` in CMake). A module may include only its own headers and those of the modules it depends on, transitively. The `f2d_check_layers` build step scans every `#include "<module>/..."` and fails the build on a violation.

```
 logger                       no dependencies
 core      -> logger          fixed-step clock, PCG32 RNG, handles + pools, event queues, config, GLM
 platform  -> core            SDL3 window, OS events, input devices -> action map, paths
 data      -> core            JSON load + validation + hot reload -> ID-indexed tables
 sim       -> core, data      world, physics, FSMs, combat, director, run    (no SDL, no GPU)
 meta      -> sim             MetaProfile, ledger commit, crash-safe save files   (no SDL)
 render    -> core, platform  SDL_GPU device, sprite batcher, ortho camera; draws SpriteDraws (it never sees sim types)
 debug_ui  -> render, platform   Dear ImGui overlay (F1 toggles); frame-time panel; later the frame-data viewer
 audio                        leaf module
 game      -> everything      top-level state stack + main loop (the executable)
 tests     -> sim, data, ...  headless GoogleTest suite (ctest)
```

**The sim/render contract:** the simulation fills a plain `RenderSnapshot` (sprite IDs, ground positions, height, facing, flash/tint flags, camera target) at the end of each tick. The game layer translates it into sprite draws (mapping each sprite ID to a texture and size), so the renderer reads no sim types and `render` never depends on `sim`. The whole game logic therefore runs headless: in unit tests, in CI without a GPU, and in fast-forward balance runs.

### World, pools and handles

- Actor counts are small (under ~40), so the world is **fixed-capacity arrays of plain structs**, not a generic ECS or struct-of-arrays. An `Actor` holds its common data plus optional component blocks (combat, AI, pickup) with presence flags.
- Actors are referenced by **generational handles** (slot index + generation). Despawning bumps the generation, so a stale handle (e.g. a target that died) safely resolves to nothing instead of a reused slot.
- **Systems are free functions over `World&`**, called in the fixed order of the tick (1.5). No system registry or virtual update calls.

### Events

One **typed queue per event type** (HitConfirmed, DamageTaken, PerfectParry, TriggerFired, SpawnRequested, PlaySound, ...). Systems push during the tick; consumers drain them at fixed points in the tick order; all queues are cleared at the end of the tick. No observer callbacks: who reacts, and in what order, is visible in one place and is deterministic.

### Determinism

- All gameplay randomness comes from our own **PCG32** with our own range/float helpers. `std::uniform_int_distribution` and friends give different results on libstdc++, libc++ and MSVC, so the same seed would build different runs on different OSes.
- Seeds derive hierarchically (run → district → room → wave) so one subsystem's draws never shift another's.
- **Guarantee:** the same seed produces the same rooms, waves, loot and market stock on every OS. **Not guaranteed:** bit-identical physics across compilers (floating point), so input-replay files are per-build debugging aids, not cross-platform features. Moving the sim to fixed-point would be the price of that; not worth it now.

### Game state stack

```
 Boot -> MainMenu -> Hub (The Roost) <-> Run
                                        |- room mode: Standard Arena | Mini-boss | Syndicate Duel
                                        |             Black Market | Healing Roost
 Pause / Settings: overlay states pushed on top (the sim below is frozen)
```

States are pushed/popped only at the end of a frame (step 8 of 1.5). Each state owns which systems tick and what is drawn.

---

## Phase 1 — Environment and Engine Architecture

### 1.1 Host setup

Everything builds and runs directly on the host. Dependencies come from FetchContent (1.2), so the host only needs a toolchain (exact commands in `README.md`):

| OS | Toolchain | Notes |
| --- | --- | --- |
| Linux (Ubuntu/Debian) | GCC or Clang, CMake ≥ 3.24, Ninja | Plus SDL3's build dependencies: X11/Wayland, audio, udev and Vulkan dev packages |
| Windows 10/11 | Visual Studio 2022 (C++ workload: MSVC, CMake, Ninja) | Build from an "x64 Native Tools" prompt or VS’s CMake integration |
| macOS | Xcode Command Line Tools, CMake, Ninja | Supported target, not yet covered by CI |

**CI** (GitHub Actions, `ci.yaml`): a build-and-test job on Ubuntu (GCC, sanitizers on) and Windows (MSVC), plus a lint job (clang-format, clang-tidy, layer check).

### 1.2 Dependency management

| Need | Choice | Why |
| --- | --- | --- |
| Window, input, gamepad, graphics | SDL3 (with its SDL_GPU API), fetched by CMake at a pinned release tag | One library for windowing, input and a modern GPU API; we use its Vulkan backend on every OS |
| Shader compilation | `glslc` (GLSL → SPIR-V), run at build time; the SPIR-V is embedded in the binary | One shader format for the one backend we target; `glslc` ships with the Vulkan SDK |
| Math | GLM | Header-only, familiar |
| Data files | nlohmann/json | Loaded and validated at runtime, hot-reloaded in dev builds; a binary cook step is added only if load times ever matter |
| Audio | miniaudio or SoLoud | Small, easy to integrate |
| Debug UI | Dear ImGui (official SDL3 platform + SDL_GPU renderer backends) | Frame-data viewer, spawn debugger, modifier inspector |
| Tests | GoogleTest (via ctest) | Headless unit tests of every module below `render` |

Policy: **one source of truth per dependency.** CMake FetchContent at pinned tags (SDL3, GLM, and later the rest), so Linux, Windows and macOS build from identical sources with no system packages. Do not mix systems for the same library.

### 1.3 Graphics backends

Backend policy: Vulkan on every OS, requested explicitly at device creation (macOS later through MoltenVK). CI uses lavapipe for smoke runs and screenshot tests.

**Verification gate (end of Phase 1):** a smoke test that opens a window, clears the screen, and logs the GPU backend (SDL_GetGPUDeviceDriver), GPU name and frame time. If the log says llvmpipe/lavapipe on your dev machine, you have silent software fallback: the GPU driver (or its Vulkan ICD) is missing or misconfigured. Log this line on every startup forever.

### 1.4 Build pipeline

```
 source + assets
          |
          v
 [CMake configure: presets debug / release]
          |
    +-----+------------------------+
    v                              v
 [Layer check] -> [Compile C++]  [Asset steps]
    |                             - glslc: GLSL -> SPIR-V, embedded
    |                             - sprite sheets -> atlases
    |                             - JSON data copied as-is (no cook)
    v                              v
 [Link game + tools] ---------> [Stage: bin/ + shaders/ + data/]
          |
          v
 [ctest: unit tests + validate_data] --fail--> STOP
          |
          v
 [Smoke run: boot, load room, 600 frames, exit 0] --fail--> STOP
          |
          v
 [Package: per-OS archive of binary + shaders/ + data/]
```

Pipeline rules:

- **Validate data in the build, not only in a playtest.** The `validate_data` test loads every JSON file through the same validator the game uses, so a malformed move record fails CI. At runtime the validator reports errors through the logger with file and field. (The `data` module provides the loader, validator helpers and hot reload. The JSON lives in `data/<table>/*.json` (today `data/moves`); the game reads it from the config key `data.root`, which defaults to the source tree's `data/` through the `F2D_DATA_DIR` compile definition, and the `validate_data` test loads the shipped files through the same `Catalog`. Staging `data/` next to the binary and hot-reload wiring arrive with packaging.)
- **Hot reload in dev:** watch the data and shader folders and reload frame data, waves and shaders without restarting.
- **Debug preset** enables AddressSanitizer and UBSan; **release preset** enables LTO.
- Saves (and release-build logs) go to the per-user folder from `SDL_GetPrefPath`; dev builds log to `./log`.

### 1.5 Core game loop

```
 INIT
  |- init logger + crash handlers; parse config; resolve paths (SDL_GetPrefPath)
  |- create window (SDL3); create SDL_GPU device; claim window
  |- set swapchain params (present mode / vsync); create pipelines
  |- load compiled shaders, atlases, JSON data tables (validated)
  |- build World: fixed pools, event queues, seed PCG32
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
 |     d. Altitude      Y jump curve + height band (no collision)  |
 |     e. Combat        overlap, resolve, hit-stop, meters         |
 |     f. Director      triggers, spawns, room flow                |
 |     g. Event drain   meters, audio, VFX, UI, save requests      |
 |     h. Snapshot      fill RenderSnapshot; keep previous+current |
 |                      clear event queues; accumulator -= STEP    |
 |                                                                 |
 | 5 alpha = accumulator / STEP                                    |
 | 6 INTERPOLATE  render pose = lerp(previous, current, alpha)     |
 | 7 RENDER   ortho camera -> sort sprites by ground Z -> batches  |
 |            -> UI/debug (ImGui) -> submit command buffer         |
 | 8 END      frame stats, hot-reload check, pending state change  |
 +-----------------------------------------------------------------+
  |
  v
 SHUTDOWN: flush save, release GPU resources (reverse order), destroy device, close window
```

Notes: the order of systems inside step 4 is a contract — write it down and never reorder casually. Keep all SDL_GPU calls (command buffers, uploads, swapchain acquire/submit) on the main thread, and never touch GPU resources from simulation code.

---

## Phase 2 — 2.5D Physics and Spatial Logic

### 2.1 The three-channel spatial model

| Channel | Owner | Who may read it |
| --- | --- | --- |
| **Ground (X, Z)** — position, velocity | Ground Physics | Collision, AI, hit detection, spawning, camera framing, presentation |
| **Altitude (Y)** — continuous height + coarse **height band** (Ground, LowAir, HighAir) | Altitude system, driven by the FSM | Y: **presentation only** (sprite offset, shadow size). Band: hit filtering and FSM rules |
| **Presentation** — screen position, depth sort | Renderer | Nothing else |

Hard rules that enforce the decoupling:

1. Collision shapes live on the ground plane: circles or capsules for push-boxes, boxes for hit/hurt-boxes. Instead of a 3D volume, each box has a **Z-thickness** (lane tolerance) so attacks hit enemies standing in roughly the same lane.
2. Ground Physics never reads Y or the band. Ever.
3. Air gameplay uses the **height band**, never raw Y comparisons. Each hitbox lists the bands it can hit (a sweep hits Ground; an anti-air hits LowAir + HighAir; a dive-bomb comes from HighAir and hits Ground). Each hurtbox takes its owner’s current band. This covers jumps, launchers and juggles, Pip’s mid-air stalls, Gideon’s dive-bombs and Nyx’s ceiling drops without any 3D collision.
4. A jump is a **timeline**: the FSM starts it, a curve driven by authored apex height and duration produces Y, and ending it emits a Landed event that the FSM consumes. Horizontal velocity is untouched unless you author an air-control scalar.

Why this matters: it removes an entire class of 3D collision edge cases and lets artists retune jump height and feel without touching combat. Only the band thresholds matter to gameplay.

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
   +--> ALTITUDE: jump pressed and band == Ground? -> start timeline
   |        -> y(t) from curve -> band = threshold(y) -> on completion: y = 0, emit Landed
   v
 PRESENTATION
   screen_x = f(x)      screen_y = g(z) + h(y)      sort_depth = z
   shadow drawn at ground (x, z), scaled by y
```

Implementation notes (conceptual):

- **Z speed is slower than X speed** by a lane-speed factor — the classic beat-’em-up trick that sells perspective.
- Normalize diagonal input so diagonals are not faster.
- **Air control is applied through the intent, not in ground physics.** Ground physics never reads height or band (rule 2), so while an actor is airborne the locomotion FSM scales its intent before physics runs.
- Sub-step movement if speed per tick could exceed an actor’s radius (prevents tunneling).
- Arena bounds are a short list of convex polygons or boxes; the sweep along X is natural because arenas are horizontal.
- Actor counts are small (under about 40), so a simple sort-and-sweep or even brute force is acceptable early. Do not over-engineer broadphase.
- **Depth sort uses ground Z only.** A jumping Bucky must never swap draw order with an enemy beside him.
- Camera: **orthographic**, with ground Z mapped to screen Y and parallax background layers. Same 2.5D look as perspective billboards, without projection or sprite-scaling problems.

### 2.3 Memory-efficient wave spawning in horizontal arenas

**Arena anatomy:** a long strip divided into beats. The camera follows the player; at a trigger the camera locks to a fight window, waves run until a clear condition, then the lock releases.

**Data model:**

- *Arena definition* — length, bounds, and an ordered list of Encounters **sorted by X**.
- *Encounter* — trigger (X threshold, prop interaction, timer, or remaining-enemy count), wave list, lock window, clear condition.
- *Wave* — a difficulty-point budget plus composition rules (allowed archetype IDs with cost and per-type caps), spawn point groups, and delay jitter.

**Memory strategy:**

1. **Fixed-capacity pools** allocated at boot for actors, projectiles, VFX and hitboxes, sized from a concurrency budget (for example, 32 live actors). No heap allocation inside the loop: spawn means take a free slot, despawn means return it.
2. **Plain structs, generational handles** (see Engine structure). At these counts struct-of-arrays layout buys nothing measurable.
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

**As built (`sim/director`):** the Director keeps one cursor through the encounters and only the next one can be armed, so a `TriggerFired` event for a later encounter waits until the cursor reaches it. A `timer` trigger counts ticks since the encounter became the next one. While an encounter runs, the Director narrows `world.bounds` to the lock window (physics then keeps everyone inside) and sets `gates_closed` and `camera_lock` for the game to draw; the clear restores the arena bounds. Archetypes and arenas are JSON tables (`data/archetypes`, `data/arenas`).

**Environmental triggers** (knock over a trash can, shatter a window, step on a vent) emit a TriggerFired event to the Director. Each trigger has three states — Armed, Fired, Spent — and lives in room-local state only; nothing about it is persisted.

---

## Phase 3 — Combat Systems and Frame Data

### 3.1 Hierarchical state machine

Three layers evaluated every step, highest priority first:

1. **Override layer** — Hit reactions, Knockdown, Rage of the Birbs, cinematic holds.
2. **Style layer** — the active style’s sub-FSM: Brawling (Gideon), Weaving (Pip), or Assassination (Nyx).
3. **Locomotion layer** — Idle, Walk, Run, Jump (sets the height band), Dash.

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

**Style identities (GAMEPLAY.md is the source of truth):**

- **Brawling (Gideon)** — slow, heavy, posture-breaking strikes; long hit-stop; hyper-armor on select moves. Built-in **rally**: a portion of recently lost HP is shown as recoverable and is regained by hitting back aggressively before it drains.
- **Weaving (Pip)** — relentless kinetic momentum: multi-dashes, rush-down, rapid combo strings. Rewards uninterrupted aggression and perfect evasion.
- **Assassination (Nyx)** — high-skill and reactive: normal attacks deal minimal damage; **perfect parries** and **precision counters** (striking during an enemy’s wind-up) deal the real damage.

### 3.2 Style-specific meters

| Style | Fills from | Penalty / decay | Payoff |
| --- | --- | --- | --- |
| Brawling | Raw damage **dealt and taken** (the masochistic loop), hits absorbed by armor | Slow decay after a grace period out of combat | Rally recovery; armor budget grows |
| Weaving | Length of the current **no-hit combo string** (gain scales with chain length) | **Taking a hit severely cuts the meter**; decays if the chain lapses | Faster chains; extra dash/cancel options |
| Assassination | **Perfect parries** and **counters during enemy wind-up** (large instant spikes); normal hits give almost nothing | Slow decay | Counter damage multiplier |

Rules: meters change **only in response to events** (HitConfirmed, DamageTaken, ComboExtended, ComboBroken, PerfectParry, WindupCounter, ArmorAbsorbed, RallyRecovered), never from inside animation code. Style swapping preserves each meter. Values are clamped, and decay begins only after a grace timer.

**Rage of the Birbs meter — two options:**

- *A (recommended):* each style meter that fills completely banks one Rage pip, and the ultimate requires all three pips. This rewards style-switching and gives the three styles a shared purpose.
- *B:* a separate meter filled by a small share of all meter gain. Simpler, but styles feel less connected.

### 3.3 Frame data

**Move record fields:** move ID; owning style; input trigger; Startup / Active / Recovery frame counts; hitbox sets per active frame (shape on the ground plane, offset, Z-thickness, height bands it hits); damage; hitstun and blockstun; knockback vector; hit-stop frames (attacker and defender separately); cancel table (from-state or input, frame range, to-state); hyper-armor frame range and armor budget; invulnerability frames; meter gains; properties (launcher, unblockable, wall-bounce, and so on).

**Pipeline:** authored JSON → validator (active frames fit inside total length, referenced IDs exist, no overlapping cancels) → flat tables indexed by move ID, built once at load → the sim reads by (move ID, frame index). Parsing happens only at load and hot reload, never inside the tick. The same validator runs in the `validate_data` test. Advantage on hit/block is computed at load and shown in the debug UI.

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

**Hit-stop:** each entity has a frozen-frame counter. While above zero, that entity’s move frame counter, animation and velocity pause — but the simulation and input buffering keep running. Duration comes from move data and may differ for attacker and defender; scale it up for finishers and last hits of a combo. Hit-stop must **not consume active frames**. The fighter FSM sets the actor's `frozen` flag while its hit-stop counter runs; ground and altitude physics skip frozen actors (their velocity and jump timeline are kept), but frozen actors still take part in push-out. Reserve *global* hit-stop for Rage activation and boss phase breaks.

**Hyper-armor:** frame ranges during which the attacker cannot be interrupted into hitstun. Rules: it absorbs up to N hits or X damage (the armor budget) before breaking; incoming damage is reduced, not erased; grabs and unblockables ignore it; it flashes visibly; absorbed hits feed the Brawling meter and its rally. Armor and invulnerability are **separate flags** — never conflate them.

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

An override-layer state with three parts: **Entry** (global hit-stop flash, brief invulnerability), **Active** (timer-driven; a unified replacement moveset regardless of base style; massive damage reduction; hyper-armor on all attacks; screen-clearing super abilities; style meters frozen), and **Exit** (cooldown; meters partly reset). In Duels, apply a reduced boss-damage multiplier or shorter duration so it cannot trivialize a fight — tuned through the same modifier system as Nine Lives (Phase 4).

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
        Mini-boss and Healing Roost: weighted, at most one each per district layer
   -> assign reward previews and difficulty tags to each node
   -> VALIDATE: every node reachable, all rules satisfied
        fail -> reroll using the next sub-seed (never patch by hand)
   -> store graph in RunState
```

**Room instance creation** (when a node is entered):

- *Standard Arena* — pick an authored arena template by district, difficulty tag and tags; fill encounters with waves from a difficulty-point budget (Phase 2.3).
- *Syndicate Duel* — select the district’s boss ID and its duel arena template; load boss frame data.
- *Black Market* — roll stock from the market table using the room seed, so re-entering never rerolls.
- *Mini-boss* — a Standard Arena template with one elite feline (archetype + elite modifier overlay) as the main encounter; drops Neckbands.
- *Healing Roost* — no hostiles; restore a share of HP.

Room types are **data**, not an enum in code: each type names its room mode, weight, placement rules and reward table, so new types need no engine change.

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
| Mini-boss | Scrolling with a fight lock | Director with one elite encounter | Elite defeated |
| Healing Roost | Static | Heal interaction; no hostiles | Player leaves |

Transition rules: modes swap **only** during a transition; **RunState is the sole carrier** between rooms (HP, Scraps, upgrades, style and Rage meters); all room-local state (triggers, live enemies, pools) is discarded. Preload the next room’s assets while the player is in Exit Select so the fade is short.

**As built (`sim/run`):** seeds derive with an integer-only splitmix64 (`deriveSeed`): run seed, district seed, one sub-seed per generation attempt and one per room node. A generated graph is checked against the hard rules (entry is one Standard room, the last layer is one Duel and only there, a Market before the Duel, no Market after a Market, per-layer type limits, every room reachable and leading on); a failing graph is rerolled from the next attempt seed, up to 32 times, never patched. Room types and districts are JSON (`data/room_types`, `data/districts`). The room flow is Intro, Active, Exit Select, Transition (loading is instant in the sim). Routing markers are the successors of the current room, standing at the arena's right edge; walking into one picks it. Standard Arena rooms run the Director; the Roost heals on entry; Market, Mini-boss and Duel are placeholders that open the exit after the intro. The ledger is filled during the run and is committed to a profile by the meta step.

### 4.3 Data architecture: permanent versus session currencies

| Store | Lifetime | Contents |
| --- | --- | --- |
| **MetaProfile** | Permanent, saved to disk | Schema version; **Cat Neckband** balance; unlock flags and upgrade levels bought with Neckbands; Nine Lives unlocked flag, last selected modifier ranks and best Heat cleared; lifetime stats; settings and input bindings |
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
- **Location:** `SDL_GetPrefPath` (the per-user data folder on each OS).
- Optional run-suspend save stores RunState plus RNG state and is deleted on load, which discourages save-scumming (a design choice — decide it early).

**As built (`meta`):** `MetaProfile` holds the Neckband balance, a run-id counter and the last committed run id, lifetime stats and the Nine Lives unlock flag (set by the first Duel victory). `beginRun` hands out the next run id (the game saves right after), and `summarizeLedger` pays each cleared room its room type's `neckbands` plus the district's `clear_bonus`, both data fields. `commitRun` applies the reward multiplier (1.0 until Nine Lives) and is all or nothing; a run id at or below the last committed one pays nothing. The save is JSON, `{schema, checksum (FNV-1a 64 of the payload), profile}`, written to `<path>.tmp` and flushed to disk, with the previous good file copied to `<path>.bak` and then the temp file renamed over `<path>`. Loading falls back to the backup, then a fresh profile, and migrations are chained steps over the profile object (none yet). Spending Neckbands, settings and bindings in the profile, and the suspend save are later steps.

### 4.4 The Nine Lives difficulty system

Per GAMEPLAY.md: unlocked by defeating the final syndicate boss for the first time. Before a run the player picks **à-la-carte modifiers** from **nine categories (the nine lives)**, for example cat attack speed, elite feline variants, limited healing. Each category has a few ranks, and each rank adds **Heat**. Total Heat sets the reward multiplier, unlocks higher-tier rewards, and gates the true endings.

**Modifier record:** ID; target (a stat or system key); operation (add, percent-add, multiply, override, clamp); value; scope (global, Arena, Duel, Market, or a specific archetype); stacking rule; priority; owning category and rank; Heat value.

```
 chosen ranks per category (total Heat)
   -> gather the modifier records of every chosen rank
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
- **Boss frame data** — applied as an **overlay patch** on top of the base tables at room load: for example shorter recovery, a longer armor window, an extra move unlocked. Base data stays untouched so modifiers can be toggled freely.
- **Economy** — Scraps drop rates, Market prices, Neckband yield multiplier.
- **Elite variants** — the same overlay mechanism that defines Mini-boss elites.
- **Player constraints** — max HP, meter fill rate, Rage duration.

Guardrails: minimum startup frames for boss moves so difficulty never becomes unreadable; maximum multipliers; a debug panel showing every active modifier and the resulting effective values.

**Storage tip:** save only the chosen ranks and the seed. Re-derive modifiers on load, so balance patches apply to existing runs and save files stay small.

### 4.5 The Roost (hub)

The hub is its own game state (not a room mode): a small walkable space with interactable NPCs and no combat systems running.

| NPC | Role | Reads / writes |
| --- | --- | --- |
| Silas (forge) | Permanent stat upgrades and prosthetic frame unlocks, paid in Neckbands | MetaProfile (atomic save after each purchase) |
| Gideon, Nyx, Pip | Loadout refinement for their style (style unlocks and per-style options) | MetaProfile loadout section |
| Run gate | Pick Nine Lives modifiers (once unlocked), start a run | Creates RunState |

---

## Production Roadmap

Durations are rough solo-developer ranges. For a first game, plan toward the upper end — or beyond.

| Milestone | Goal | Exit criteria | Estimate |
| --- | --- | --- | --- |
| **M0 — Pipeline** (Phase 1) | Logger, core, platform, render, debug UI; native builds on Linux + Windows | Window clears with a real GPU in the log; ImGui panel shows frame time; CI builds and runs ctest; a sprite moves on screen | 2–4 weeks |
| **M1 — Gray-box movement** (Phase 2) | X/Z controller, visual jump, one horizontal arena | Bucky moves and jumps with correct depth sorting; one trigger spawns a wave from pools; dummy enemies | 4–6 weeks |
| **M2 — Combat slice** (Phase 3a) | One style, frame-data pipeline, hit-stop, height bands | Validated, hot-reloadable frame tables; hitbox debug overlay; one enemy archetype that fights back; meter fills | 6–8 weeks |
| **M3 — Duel prototype** (Phase 3b) | One boss, hyper-armor, phases | Fully playable 1v1 with readable telegraphs and a phase break | 4–6 weeks |
| **M4 — Run loop** (Phase 4a) | Room graph, markers, room modes (Arena, Duel, Market first) | A complete run from first room to first Duel, with a Black Market in between | 4–6 weeks |
| **M5 — Meta layer** (Phase 4b) | RunState, MetaProfile, Neckband ledger, The Roost hub (Silas’s forge; Gideon, Nyx, Pip loadouts) | Quit and relaunch preserves Neckbands; crash-safe saves tested | 3–4 weeks |
| **M6 — Style breadth** | Remaining two styles, Rage of the Birbs, content passes | All three styles viable; Rage tuned in Arenas and Duels | 8–12 weeks |
| **M7 — Nine Lives and ship** | Modifier pipeline, Mini-boss and Healing Roost rooms, balance, polish, packaging | All nine categories selectable with Heat; full playthrough stable; per-OS archives produced | 6–8 weeks |

Milestones M0–M5 form your **vertical slice**: if it is fun there, expand. If it is not, fix it there — not in M6.

### Key risks and cut lines

1. **Platform drift** — build and run on Windows (and ideally macOS) from M0 onward, not just Linux; CI covers Linux + Windows on every push.
2. **Scope** — three styles, Rage, Duels and nine Nine Lives categories are a lot for a debut. Cut in this order: Nine Lives from nine categories to three; Weaving or Assassination ships later as an unlock; Black Market uses a fixed rotating stock.
3. **Frame-data tuning time** — build the debug overlay and frame-step tools in M2, not later.
4. **Content starvation** — a rogue-lite needs enough arena templates to feel varied; budget authoring time for them explicitly.
5. **Art pipeline** — fix atlas format, animation naming and frame-data linkage before producing bulk sprites.