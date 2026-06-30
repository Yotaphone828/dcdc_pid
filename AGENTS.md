# Repository Guidelines

## Project Structure & Module Organization

This repository is a Keil uVision STM32F10x firmware project for a DC-DC/PID-style embedded application. Keep application logic in `User/`: `main.c` contains initialization and the main loop, while `stm32f10x_it.c/.h` holds interrupt handlers. Board-level drivers live in `HARDWARE/`, including OLED and INA226 code plus font/bitmap headers. Vendor CMSIS/startup files are in `Start/`, and STM32 Standard Peripheral Library sources are in `Library/`. Keil build outputs are under `Objects/` and `Listings/`; avoid hand-editing generated `.o`, `.d`, `.crf`, `.map`, `.axf`, and HTML reports.

## Build, Test, and Development Commands

- Open `Project.uvprojx` in Keil uVision and build target `Target 1`.
- Use `Project.uvoptx` for local uVision options; avoid committing machine-only UI changes unless intentional.
- From Bash, inspect sources with `rg "symbol" ./User ./HARDWARE ./Library ./Start`.
- Clean/rebuild from uVision when changing startup, clock, linker scatter, or peripheral library files.

There is no Makefile or scripted CI in this repository. If adding command-line builds later, document the exact compiler, target MCU, and output artifact path.

## Coding Style & Naming Conventions

Use C89/C99-compatible embedded C consistent with the current codebase. Keep one hardware feature per driver pair, for example `HARDWARE/INA226.c` and `HARDWARE/INA226.h`. Use descriptive peripheral-style function names such as `Vin_ADC_Init`, `INA226_GPIO_Init`, and `OLED_ShowString`. Keep macros in headers, types from the STM32 library (`u16`, `u32`, `GPIO_InitTypeDef`) where already used, and prefer `static` for file-local helpers. Preserve tab/space style in nearby code; do not reformat vendor library files just for style.

## Testing Guidelines

No unit-test framework is currently configured. Validate firmware by building without warnings in Keil, flashing the STM32F103 target, and checking OLED voltage/current/power readings against bench instruments. For changes touching ADC, I2C, EXTI, clock, or interrupt code, record the hardware setup and observed values in the PR description.

## Commit & Pull Request Guidelines

Git history is not available in this checkout, so use concise imperative commit messages such as `Add INA226 calibration guard` or `Fix EXTI0 initialization`. Pull requests should describe the firmware behavior changed, list affected files, include build status, and summarize hardware verification. Attach screenshots or OLED readings when UI output changes. Keep generated Keil output changes out of reviews unless required for release.

## Agent-Specific Instructions

Work from the project root, prefer relative paths, and use native Bash commands. Do not use `bash -lc`, `cmd`, PowerShell, or `&&` command chaining. Use semicolons only when chaining is necessary.
