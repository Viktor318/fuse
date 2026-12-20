# Build a host for Fuse

Use this guide to build an application that controls Fuse through its C source interface. Fuse does not supply an installed SDK or a stable binary ABI.

If you only need the standalone emulator, use the normal `configure` and `make` procedure. The standalone application controls its command line, settings file, dialogs, and event loop. See the [embedding reference](embedding-reference.md) for the standalone application adapter.

## Host API release notes (unreleased)

- Query `fuse_host_copy_rzx_state()` rather than mirroring recording flags. Use `fuse_host_copy_rzx_rollback_list(&list)` and `fuse_host_select_rzx_rollback_point(list->generation, ordinal, &request)` for delayed picker replies. Free the list with `fuse_rzx_rollback_list_free()`. Refresh on `STALE`.
- Use `fuse_host_copy_tape_catalog()` for typed blocks and ordered UTF-8 archive fields alongside the existing formatted tape rows. Discard stale browser actions in the host: `fuse_host_select_tape_block()` always targets the current tape. Free the copy with `fuse_tape_catalog_free()`.
- Pass a physical Poke Finder match directly to `fuse_host_add_poke_watchpoint()`. Use `fuse_host_invalidate_display()` after visible memory edits. No private RAM mapping or display globals are required.

The rollback list replaces the previous raw frame array and unchecked ordinal selection. Migrate `fuse_host_copy_rzx_rollback_points()` and `fuse_host_rollback_rzx_to()` together. Use the generation from the displayed list, not a fresh query when the user replies. For the latest snapshot, `fuse_host_rollback_rzx()` still needs no list. See the [embedding reference](embedding-reference.md) for lifetimes, error handling and decision rules.

## Build the engine and host

1. Configure Fuse with output services that the host can use. Use the matching libspectrum build. If you supply a filesystem backend, select it before the first filesystem operation. Fuse and libspectrum use the same backend. See [filesystem requirements](libspectrum-filesystem.md).
2. Build Fuse. Use the configured Makefile with `examples/host-consumer.mk`. The `host-consumer-archive` target links `libfuse.la`. The `host-consumer-source` target links the configured engine objects, including the scaler, timer, and audio objects. Both example targets link the selected adapter objects. Do not mix objects or generated headers from different builds.
3. Include `fuse-host.h`. Include the input, media, or memory header if you need its operations. The example targets stage these headers in `host-include/`. To use the settings or debugger interface, supply the matching build headers separately. The example targets do not stage these headers.

See the [SDL example](embedding-reference.md#sdl-owned-event-loop-probe) for build commands and checks.

## Start the engine and manage settings

1. Start the frontend and output services that Fuse will use. Keep these services and the ROM provider context available until `fuse_shutdown()` returns.
2. Use `fuse_host_prepare()` with a `fuse_host_config`, or use `fuse_host_prepare_settings()` with an initialized `settings_info`. For bulk settings, include `fuse-host-settings.h` and use the `settings.h` from the same build. Both preparation functions now require a third argument: `NULL` or a pointer to a zero-initialized `fuse_host_callbacks` table with the desired fields set. Move diagnostic registration from the old config setter or diagnostics-specific preparation entry to `diagnostic` and `diagnostic_context`. Fuse copies the table; keep callbacks and contexts valid through shutdown or failed preparation cleanup. See [Bulk startup settings](embedding-reference.md#bulk-startup-settings). Fuse copies the startup settings and copies ROM bytes before it releases the provider's result.
3. Keep settings storage in the host. Fuse does not load or save settings during host preparation. To use the Fuse settings-file format, link the optional `settings-file.o`. To use a different store or no store, omit it. Do not link `settings-legacy.o` unless you need the standalone application adapter.
4. Keep startup media paths, communication endpoints, and debugger commands out of the startup settings record. Attach media and configure endpoints with host operations after preparation.

Replace direct machine access with `fuse_host_copy_machine_info()` and populate selectors with `fuse_host_copy_machine_list()`. Free the independent copies with `fuse_host_machine_info_free()` and `fuse_host_machine_list_free()`. For timer scheduling, register `machine_reset` and `machine_reset_context` before preparation. Record `(double)processor_speed / tstates_per_frame` there; update the timer outside Fuse before execution resumes. No frame polling or core timer hooks are required. See [Machine observation and scheduling](embedding-reference.md#machine-observation-and-scheduling).

To change settings during a session, copy the current record, edit it, and submit it between turns. If Fuse returns `FUSE_HOST_OPERATION_NEEDS_RESET`, no changes take effect. Ask for permission if necessary. Submit the record again with reset permission only if the user accepts. A ROM-only edit takes effect at the next ROM load. A change to the selected machine loads the ROMs for that machine. See [runtime settings](embedding-reference.md#runtime-settings).

## Run the engine

- Call `fuse_run_frame()` or `fuse_run_tstates()` between host events. A T-state budget measures emulated time. An instruction or due event can cause the turn to exceed the budget. A turn does not process legacy UI events. It can wait for pacing, audio, or synchronous I/O.
- For Microdrives, copy slot information with `fuse_host_copy_microdrive_info()` and dispose of it with `fuse_microdrive_info_free()`. Save As replaces an existing backing name, but keep the first save path of an unnamed cartridge in the host.
- Reserve `fuse_host_release_all()` for loss of all physical inputs. Keep a host ledger of held keys for keyboard-only releases. Overlapping keyboard and joystick mappings require aggregation at the resolved destination; Fuse does not yet track per-source ownership.
- Translate native input in the host. The Spectrum-key operation sends matrix input, not native shortcuts. Use `fuse_host_set_paused(1)` to pause and `fuse_host_set_paused(0)` to resume. Withholding turns does not have the same effect: Pause can stop audio and finalize competition RZX recording.
- Supply the user-selected tape path to `fuse_host_insert_tape_file()` to insert a tape without autoload. If replacement of a modified tape returns a decision ID, reply with `fuse_host_answer_tape_eject()`.
- If Quit returns a decision, answer it before shutdown. Fuse can return more than one decision in sequence. A parked turn does not answer a decision. A failed save or replacement can leave some changes in effect.
- Call `fuse_shutdown()` before you stop services that Fuse uses.

Make all engine calls from one owner thread. If the UI uses a different thread, send requests to the owner thread and return copied values to the UI. Follow the toolkit's thread rules. The worker example does not interrupt a blocked turn or show that a toolkit renderer can run on a worker thread.
