# ADR 0001: Use fm1-base as the FM-1 platform

- Status: Accepted
- Date: 2026-11-28

## Context
The FM-1 has integrated 2.4 GHz Wi-Fi, but stock firmware does not provide a supported add-on runtime for a second firmware application. A custom firmware is therefore a replacement image. fm1-base provides a platform layer, own Wi-Fi/BLE stacks, host/browser simulation, and an optional Ableton Link component.

## Decision
Build ROMPLR on fm1-base and felucca-bsp. Use the own Wi-Fi stack and, if BLE MIDI is included, the own BLE stack. Enable native Ableton Link.

## Consequences
- The firmware is GPL-3.0-only when Link is enabled.
- The upstream platform is beta; pin revisions and isolate it behind a small adapter.
- Wi-Fi/BLE coexistence must be tested on the physical device.
- The own Wi-Fi stack is UDP-oriented and does not imply an embedded TCP web server.
- The firmware replaces stock; maintain a verified recovery route.
