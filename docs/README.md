# Documentation

Development notes are written in Spanish, like the original game.

## Current

| Document | Topic |
|---|---|
| [PLATFORM.md](PLATFORM.md) | How the Amiga platform layer runs the literal engine: DOS timeline, emulated VGA on OCS bitplanes, PC speaker on Paula, input. |
| [WORKBENCH.md](WORKBENCH.md) | Workbench startup, Chip/any-memory hunks, the icon and how it was tested. |
| [DOS-ORACLE.md](DOS-ORACLE.md) | Measuring the original under DOSBox. |
| [RNG-ORACLE.md](RNG-ORACLE.md) | Turbo Pascal `Random` and `Randomize`, reproduced bit for bit. |
| [VIDEO-TIMING.md](VIDEO-TIMING.md), [FPS-AUDIT.md](FPS-AUDIT.md) | Game speed and frame pacing compared with the original. |
| [PLANAR-PERFORMANCE.md](PLANAR-PERFORMANCE.md) | Cost of drawing in planar memory on a 68000. |
| [BOOT-AUDIT.md](BOOT-AUDIT.md) | The bootable disk and its launcher. |
| [SOURCE-RECOVERY.md](SOURCE-RECOVERY.md) | Where the original sources come from and how they were verified. |
| [../tests/oracle/TRACE-SPEC.md](../tests/oracle/TRACE-SPEC.md) | Trace format shared by the Pascal oracle and the C engine. |

## Archive

[history/](history/) keeps the reports of earlier stages of the port. They may mention files that no longer exist. [evidence/](evidence/) holds the measurements (JSON) those reports and the current documents cite.
