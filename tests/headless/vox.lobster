// Run from the Lobster root: bin/lobster tests/headless/vox.lobster
// Tests where cg.load_vox puts the models of a MagicaVoxel scene, using small files made here.
import std
import vec

def i32(i:int):
    let s = "".write_int32_le(0, i)
    return s

def chunk(id:string, content:string):
    return id + i32(content.length) + i32(0) + content

def str(s:string):
    return i32(s.length) + s

def dict(kvs:[string]):
    return i32(kvs.length / 2) + concat_string(map(kvs) kv: str(kv), "")

def model(size:int3, voxels:[int3]):
    let xyzi = map(voxels) v: "".write_int32_le(0, v.x | (v.y << 8) | (v.z << 16) | (1 << 24))
    return chunk("SIZE", i32(size.x) + i32(size.y) + i32(size.z)) +
           chunk("XYZI", i32(voxels.length) + concat_string(xyzi, ""))

// The three kinds of nodes in a scene: a transform, a group and a shape (a model by index).
def ntrn(id:int, child:int, attribs:[string], frame:[string]):
    return chunk("nTRN", i32(id) + dict(attribs) + i32(child) + i32(-1) + i32(-1) + i32(1) +
                         dict(frame))

def ngrp(id:int, children:[int]):
    return chunk("nGRP", i32(id) + dict([]) + i32(children.length) +
                         concat_string(map(children) c: i32(c), ""))

def nshp(id:int, model:int):
    return chunk("nSHP", i32(id) + dict([]) + i32(1) + i32(model) + dict([]))

def load(chunks:[string]):
    let main = concat_string(chunks, "")
    let file = "VOX " + i32(150) + "MAIN" + i32(0) + i32(main.length) + main
    let blocks, err = cg.load_vox("test", false, file)
    return blocks, err or ""

// Two copies of an object, and two of a group that has another object in it.
do():
    let blocks, err = load([
        model(int3 { 2, 2, 2 }, [ int3_0 ]),
        model(int3 { 4, 2, 2 }, [ int3_x ]),
        ntrn(0, 1, [], []),
        ngrp(1, [ 2, 3, 5, 6 ]),
        ntrn(2, 4, [ "_name", "left" ], [ "_t", "-10 0 0" ]),
        ntrn(3, 4, [ "_name", "right" ], [ "_t", "10 0 0" ]),
        nshp(4, 0),
        ntrn(5, 7, [], [ "_t", "0 0 20" ]),
        ntrn(6, 7, [], [ "_t", "0 0 30" ]),
        ngrp(7, [ 8 ]),
        ntrn(8, 9, [ "_name", "grouped" ], [ "_t", "1 2 3" ]),
        nshp(9, 1),
    ])
    assert err == ""
    assert equal(map(blocks) b: cg.name(b), [ "left", "right", "grouped", "grouped" ])
    assert equal(map(blocks) b: cg.offset(b), [ int3 { -10, 0, 0 }, int3 { 10, 0, 0 },
                                                int3 { 1, 2, 23 }, int3 { 1, 2, 33 } ])
    assert equal(map(blocks) b: cg.size(b).x, [ 2, 2, 4, 4 ])
    // Each is a block of its own.
    cg.set(blocks[0], int3_0, int3_1, 0)
    assert equal(map(blocks) b: cg.get(b, int3_0), [ 0, 1, 0, 0 ])

// As many objects as models, but one of the models is there twice and the other not at all.
do():
    let blocks, err = load([
        model(int3 { 2, 2, 2 }, [ int3_0 ]),
        model(int3 { 4, 2, 2 }, [ int3_x ]),
        ntrn(0, 1, [], []),
        ngrp(1, [ 2, 4 ]),
        ntrn(2, 3, [], [ "_t", "-10 0 0" ]),
        nshp(3, 0),
        ntrn(4, 5, [], [ "_t", "10 0 0" ]),
        nshp(5, 0),
    ])
    assert err == ""
    assert equal(map(blocks) b: cg.offset(b), [ int3 { -10, 0, 0 }, int3 { 10, 0, 0 } ])

// Turning a group also moves what is in it. The rotation takes x to y, and y to -x.
do():
    let blocks, err = load([
        model(int3 { 4, 2, 2 }, [ int3_0 ]),
        model(int3 { 3, 1, 1 }, [ int3_0 ]),
        ntrn(0, 1, [], []),
        ngrp(1, [ 2 ]),
        ntrn(2, 3, [], [ "_r", "17", "_t", "0 0 5" ]),
        ngrp(3, [ 4, 6 ]),
        ntrn(4, 5, [], [ "_t", "10 0 0" ]),
        nshp(5, 0),
        ntrn(6, 7, [], [ "_t", "10 3 0" ]),
        nshp(7, 1),
    ])
    assert err == ""
    assert equal(map(blocks) b: cg.size(b), [ int3 { 2, 4, 2 }, int3 { 1, 3, 1 } ])
    assert cg.get(blocks[0], int3 { 1, 0, 0 }) == 1
    // An odd size is one lower on the axis that got flipped, since its center is rounded down.
    assert equal(map(blocks) b: cg.offset(b), [ int3 { 0, 10, 5 }, int3 { -4, 10, 5 } ])

// A group that is inside itself.
do():
    let _, err = load([
        model(int3 { 2, 2, 2 }, [ int3_0 ]),
        ntrn(0, 1, [], []),
        ngrp(1, [ 2, 0 ]),
        ntrn(2, 3, [], []),
        nshp(3, 0),
    ])
    assert err != ""

print "vox tests passed"
