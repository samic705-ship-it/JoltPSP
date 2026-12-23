# JoltPSP

An experimental Java ME emulator project for
the PlayStation Portable.

## Version 0.3

- Native PSP application
- Java game library browser
- JAR signature detection
- CPU frequency control
- Available memory monitoring
- Automatic GitHub Actions builds

## Development status

The Java virtual machine, MIDP runtime and
3D rendering implementation are not included yet.

## Installation

Copy PSP/GAME/JoltPSP to your PSP storage.
Place Java game archives inside the games directory.

## Controls

D-pad: Navigate
Cross: Game information
Square: Toggle CPU frequency
Triangle: Rescan games
Circle: Exit or return

## JAR Engine v0.2

- Manifest extraction
- Stored and DEFLATE compression
- MIDlet identification
- Game metadata
- Manifest CRC verification

Java bytecode execution is not implemented yet.

## Java Class Loader v0.3

- Main MIDlet class extraction
- Java class header inspection
- Constant pool parsing
- Main-class API reference detection
- Class CRC verification
- Bounded archive extraction

This is not yet a JVM.
Java bytecode execution is pending.
