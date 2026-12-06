# AI Usage

This document transparently outlines how artificial intelligence has been used in the development of **Minimal-Engine**, where human authorship sits, and how changes are reviewed.

## Authorship and Scope

* **Core logic:** The core of the engine and the logic it already ran on are almost entirely mine. AI assistance in this area was mainly used to help modularize and structure code without altering the underlying logic that already worked.

* **Outside the core:** Most AI usage across the project has taken place outside the core engine (such as supporting tools, kits, documentation, and general development help).

* **Shaders and physics:** Within the core, AI assistance has touched shaders and physics, with physics being roughly a **50/50** split between my own work/direction and AI assistance.

* **HTML and Rust:** For anything involving HTML and Rust, human involvement has primarily been about design and defining how things should work, with AI handling much of the implementation.

* **Performance work:** Rather than just basic performance testing or minor tweaks like `farclip`, AI assistance has been used to implement concrete optimizations that I conceived at the idea/design level (such as `fastcore`).

## Reviews and Caveats

* Everything goes through human review and testing before being accepted into the project, though things can still slip through the cracks.

* Final architectural direction, gameplay goals, and responsibility for the repository remain with the project author.

## Notes for Contributors

If you submit changes or open an issue involving AI-assisted work, please make sure the code builds cleanly, is tested on your setup, and clearly describes what was verified.