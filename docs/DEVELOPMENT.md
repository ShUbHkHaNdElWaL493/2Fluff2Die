# Development

Building *2Fluff2Die* entirely in C++ within a Dockerized environment requires a strict separation of engine architecture, state management, and gameplay logic. Operating a GUI application like a 2.5D game from inside a container means you will treat your game loop much like a real-time simulation, prioritizing precise memory management and modular system design.

**Phase 1: Environment & Containerization**

* Write a `Dockerfile` pulling a base Linux image to install C++ build tools (CMake, GCC/Clang) and a graphics framework like SDL2, SFML, or Raylib.
* Configure X11 socket forwarding in your `docker run` command so the container can render the game window on your host machine display.
* Establish your `CMakeLists.txt` to manage dependencies, link your graphics libraries, and compile your C++ source into a single executable.

**Phase 2: Core Loop & Architecture**

* Implement the primary game loop: poll inputs, update game state (physics, logic), and render graphics.
* Adopt an Entity Component System (ECS) or robust object-oriented hierarchy for memory efficiency when managing hordes of feline enemies.
* Build a collision detection system constrained strictly to horizontal planes, ignoring vertical gravity mechanics to match your arena design.

**Phase 3: The Combat Engine & State Machines**

* Use the State Design Pattern for Bucky's combat styles, creating separate classes for the Brawling (Gideon), Weaving (Pip), and Assassination (Nyx) styles.
* Program the "Rage of the Birbs" meter as a global variable that, when filled, forces a state override to Bucky's ultimate moveset with hardcoded damage reduction.
* Implement distinct meter-fill logic: damage taken/dealt for Brawling, consecutive hits for Weaving, and precise frame-window parries for Assassination.

**Phase 4: Arena Management & Routing**

* Create a `RoomManager` class that parses data files (JSON/XML) to spawn specific enclosed arenas and trigger environmental wave spawners (trash chutes, doors).
* Program the *Tekken*-style 1v1 camera lock for Syndicate Duels, ensuring the viewport dynamically scales to keep Bucky and the boss in frame.
* Build the routing interface that halts gameplay upon room completion, displays 2-3 randomized `NextRoom` objects, and reveals their specific rewards.

**Phase 5: Economy & Meta-Progression**

* Define global save-state variables for Cat Neckbands to persist across deaths for use at Silas's forge.
* Create a volatile inventory for Stolen Yarn/Scraps that resets to zero upon death.
* Design the Black Market Vulture NPC logic to subtract Scraps and apply temporary stat multipliers or cursed debuffs for the current run.

**Phase 6: The "Nine Lives" Post-Game System**

* Implement a pre-run initialization menu that reads a list of active modifier booleans (e.g., `enemy_speed_multiplier`, `elite_spawn_rate`).
* Inject these variables into your `RoomManager` and `Enemy` classes so they dynamically scale stats or alter behaviors based on the selected modifiers.

**Development Flowchart**

* **1. Build Foundation:** Dockerfile Setup -> X11 Rendering Verification -> CMake Configuration
* **2. Engine Core:** Main Game Loop -> Input Handling -> Horizontal Collision Physics
* **3. Combat Systems:** Base Player Controller -> State Pattern (Stances) -> Rage Meter Logic
* **4. Level Logic:** Room Transitions -> Wave Spawner -> Enemy AI & Crowd Control
* **5. Economy & Routing:** Scrap/Neckband Tracking -> Exit Marker UI -> Black Market Encounters
* **6. Meta & Post-Game:** The Last Nest Hub -> Silas's Forge Upgrades -> "Nine Lives" Modifiers