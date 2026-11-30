# ADR 0003: Separate sample storage from the instrument engine

- Status: Proposed
- Date: 2026-11-28

## Context

The unmodified FM-1 has no microSD slot and uses a 1 MiB SPI NOR flash shared by boot, application, settings, and user data. The community microSD board is experimental; limited card mounting/reading has been demonstrated, but writes and sample streaming are not yet release-validated.

The existing 1,718-patch MPC Sample library lives on a separate branch and is not a feasible assumption for the stock FM-1's available flash.

## Options

1. **Stock hardware first:** ship a small curated sample pack embedded in a measured resource area; add a storage abstraction so a later SD backend can be introduced.
2. **Modded hardware first:** target the experimental microSD board and full library, accepting a hardware build and additional bring-up risk.

## Proposed direction

Prefer stock-hardware compatibility for the first FM-1 release, with a compact curated patch pack and a storage abstraction. Keep the microSD backend as a later hardware-specific milestone after read/write, streaming, and soak tests.

## Consequences

- Patch/sample metadata and sample reads must be abstracted from the audio engine.
- The first release cannot promise the full 1,718-patch bank.
- Exact sample-pack size and polyphony remain measurement-driven.
- The storage target must be confirmed before sample packaging work begins.
