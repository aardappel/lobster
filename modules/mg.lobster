// Utility functions to go along with the mg (mesh gen) builtins.

// These are versions of built-in transform and state functions that restore
// the state after executing body.

namespace mg

def translate(vec, body):
    push_transform()
    defer: pop_transform()
    translate(vec)
    body()

def scale(f, body):
    push_transform()
    defer: pop_transform()
    scale(f)
    body()

def scale_vec(vec, body):
    push_transform()
    defer: pop_transform()
    scale_vec(vec)
    body()

def rotate(axis, angle, body):
    push_transform()
    defer: pop_transform()
    rotate(axis, angle)
    body()

def color(col, body):
    push_transform()
    defer: pop_transform()
    color(col)
    body()

def smooth(sm, body):
    push_transform()
    defer: pop_transform()
    smooth(sm)
    body()
