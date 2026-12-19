/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The protocols beyond the core this backend speaks, as tables the library
 * marshals by: xdg-shell, pointer constraints, relative pointer, xdg-foreign
 * (a toplevel's handle, for the portal's dialog) and xdg-decoration. An
 * argument's interface is named where it is one of these; the core's are
 * left NULL, as the library looks them up only for events that carry an
 * object, and none of these do. */
#include "fluxion_platform_wayland_internal.h"

static const wl_interface *none[6];

#define WL_INTERFACE(var, name, methods, events) \
    const wl_interface var = {name, 1, (int)FX_COUNT(methods), methods, (int)FX_COUNT(events), events}
#define WL_REQUESTS(var, name, methods) const wl_interface var = {name, 1, (int)FX_COUNT(methods), methods, 0, NULL}

/* --- xdg-shell ---------------------------------------------------------------- */

static const wl_interface *xdg_surface_types[] = {&wl_xdg_surface, NULL};
static const wl_interface *toplevel_types[] = {&wl_xdg_toplevel};
static const wl_message wm_base_requests[] = {
    {"destroy", "", none}, {"create_positioner", "n", none}, {"get_xdg_surface", "no", xdg_surface_types}, {"pong", "u", none}};
static const wl_message wm_base_events[] = {{"ping", "u", none}};
WL_INTERFACE(wl_xdg_wm_base, "xdg_wm_base", wm_base_requests, wm_base_events);

static const wl_message xdg_surface_requests[] = {{"destroy", "", none}, {"get_toplevel", "n", toplevel_types}, {"get_popup", "n?oo", none},
                                                  {"set_window_geometry", "iiii", none}, {"ack_configure", "u", none}};
static const wl_message xdg_surface_events[] = {{"configure", "u", none}};
WL_INTERFACE(wl_xdg_surface, "xdg_surface", xdg_surface_requests, xdg_surface_events);

static const wl_message toplevel_requests[] = {
    {"destroy", "", none}, {"set_parent", "?o", toplevel_types}, {"set_title", "s", none}, {"set_app_id", "s", none},
    {"show_window_menu", "ouii", none}, {"move", "ou", none}, {"resize", "ouu", none}, {"set_max_size", "ii", none},
    {"set_min_size", "ii", none}, {"set_maximized", "", none}, {"unset_maximized", "", none}, {"set_fullscreen", "?o", none},
    {"unset_fullscreen", "", none}, {"set_minimized", "", none}};
static const wl_message toplevel_events[] = {{"configure", "iia", none}, {"close", "", none}};
WL_INTERFACE(wl_xdg_toplevel, "xdg_toplevel", toplevel_requests, toplevel_events);

/* --- Pointer constraints and relative motion ------------------------------------- */

static const wl_interface *lock_types[] = {&wl_locked_pointer, NULL, NULL, NULL, NULL};
static const wl_interface *confine_types[] = {&wl_confined_pointer, NULL, NULL, NULL, NULL};
static const wl_message constraints_requests[] = {
    {"destroy", "", none}, {"lock_pointer", "noo?ou", lock_types}, {"confine_pointer", "noo?ou", confine_types}};
WL_REQUESTS(wl_pointer_constraints, "zwp_pointer_constraints_v1", constraints_requests);

static const wl_message locked_requests[] = {{"destroy", "", none}, {"set_cursor_position_hint", "ff", none}, {"set_region", "?o", none}};
static const wl_message locked_events[] = {{"locked", "", none}, {"unlocked", "", none}};
WL_INTERFACE(wl_locked_pointer, "zwp_locked_pointer_v1", locked_requests, locked_events);
static const wl_message confined_requests[] = {{"destroy", "", none}, {"set_region", "?o", none}};
static const wl_message confined_events[] = {{"confined", "", none}, {"unconfined", "", none}};
WL_INTERFACE(wl_confined_pointer, "zwp_confined_pointer_v1", confined_requests, confined_events);

static const wl_interface *relative_types[] = {&wl_relative_pointer, NULL};
static const wl_message relative_manager_requests[] = {{"destroy", "", none}, {"get_relative_pointer", "no", relative_types}};
WL_REQUESTS(wl_relative_manager, "zwp_relative_pointer_manager_v1", relative_manager_requests);
static const wl_message relative_requests[] = {{"destroy", "", none}};
static const wl_message relative_events[] = {{"relative_motion", "uuffff", none}};
WL_INTERFACE(wl_relative_pointer, "zwp_relative_pointer_v1", relative_requests, relative_events);

/* --- xdg-foreign and xdg-decoration ----------------------------------------------- */

static const wl_interface *exported_types[] = {&wl_exported, NULL};
static const wl_message exporter_requests[] = {{"destroy", "", none}, {"export_toplevel", "no", exported_types}};
WL_REQUESTS(wl_exporter, "zxdg_exporter_v2", exporter_requests);
static const wl_message exported_requests[] = {{"destroy", "", none}};
static const wl_message exported_events[] = {{"handle", "s", none}};
WL_INTERFACE(wl_exported, "zxdg_exported_v2", exported_requests, exported_events);

static const wl_interface *decoration_types[] = {&wl_decoration, &wl_xdg_toplevel};
static const wl_message decoration_manager_requests[] = {{"destroy", "", none}, {"get_toplevel_decoration", "no", decoration_types}};
WL_REQUESTS(wl_decoration_manager, "zxdg_decoration_manager_v1", decoration_manager_requests);
static const wl_message decoration_requests[] = {{"destroy", "", none}, {"set_mode", "u", none}, {"unset_mode", "", none}};
static const wl_message decoration_events[] = {{"configure", "u", none}};
WL_INTERFACE(wl_decoration, "zxdg_toplevel_decoration_v1", decoration_requests, decoration_events);
