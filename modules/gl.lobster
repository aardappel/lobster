import std

namespace gl

enum_flags window_init:
    window_init_fullscreen = 1   // If not set, windowed.
    window_init_no_vsync         // If not set, (adaptive) vsync.
    window_init_linear_color     // If not set, SRGB.
    window_init_native           // If not set, borderless (if fullscreen).
    window_init_maximized        // If not set, normal window (if windowed).
    window_init_no_resizable     // If not set, window is resizable (if windowed).
    window_init_borderless       // If not set, window is bordered (if windowed).
    window_init_fixed_vsync      // If not set, use adaptive vsync.
    window_init_headless         // Windows/Linux: CPU graphics state, no window or GL context.

// Used for built-in gl.save_mesh()
enum model_format:
    mf_ply
    mf_iqm

// These are versions of built-in transform and state functions that restore
// the state after executing body.

def color(col, body):
    let old = color(col)
    defer: color(old)
    body()

def blend(mode, body):
    let old = blend(mode)
    defer: blend(old)
    body()

def line_mode(on, body):
    let old = line_mode(on)
    defer: line_mode(old)
    body()

def translate(vec, body):
    push_model_view()
    defer: pop_model_view()
    translate(vec)
    body()

def rotate_x(vec, body):
    push_model_view()
    defer: pop_model_view()
    rotate_x(vec)
    body()

def rotate_y(vec, body):
    push_model_view()
    defer: pop_model_view()
    rotate_y(vec)
    body()

def rotate_z(vec, body):
    push_model_view()
    defer: pop_model_view()
    rotate_z(vec)
    body()

def scale(factor, body):
    push_model_view()
    defer: pop_model_view()
    scale(factor)
    body()

def scissor(topleft, size, body):
    let oldtl, oldsz = scissor(topleft, size)
    defer: scissor(oldtl, oldsz)
    body()

// For backwards compatibility, don't use.
def update_bind_buffer_object(name, buf, ssbo, res = nil):
    res = assert update_buffer_object(buf, ssbo, -1, nil, false)
    assert bind_buffer_object(name, res)
    return res

// Add this at the end of your rendering.
def printscreen_screenshot():
    if button("printscreen") == 1:
        screenshot("screenshot-" + date_time_string_format("%Y-%m-%d-%H-%M-%S") + ".png")
