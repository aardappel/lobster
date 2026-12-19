// Copyright 2014 Wouter van Oortmerssen. All rights reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "lobster/stdafx.h"

#include "lobster/vmdata.h"
#include "lobster/glinterface.h"
#include "lobster/glincludes.h"

int GenBO_(string_view name, int type, size_t bytesize, const void *data, bool dyn) {
    int bo;
    GL_CALL(glGenBuffers(1, (GLuint *)&bo));
    GL_CALL(glBindBuffer(type, bo));
    GL_CALL(glBufferData(type, bytesize, data, dyn ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW));
    GL_NAME(GL_BUFFER, bo, name);
    LOG_DEBUG("GPU ALLOC BUFFER: ", bytesize / 1024, " K ", name);
    return bo;
}

void DeleteBO(int id) {
    GL_CALL(glDeleteBuffers(1, (GLuint *)&id));
}

size_t AttribsSize(string_view fmt) {
    size_t size = 0;
    for (auto c : fmt) {
        switch (c) {
            case 'P': case 'N':           size += 12; break;
            case 'p': case 'n': case 'T': size +=  8; break;
            case 'C': case 'W': case 'I': size +=  4; break;
            default: assert(0);
        }
    }
    return size;
}

GLenum GetPrimitive(Primitive prim) {
    switch (prim) {
        default: assert(0); [[fallthrough]];
        case PRIM_TRIS:  return GL_TRIANGLES;
        case PRIM_FAN:   return GL_TRIANGLE_FAN;
        case PRIM_LOOP:  return GL_LINE_LOOP;
        case PRIM_POINT: return GL_POINTS;
    }
}

Surface::Surface(string_view name, span<int> indices, Primitive _prim)
    : numidx(indices.size()), prim(_prim) {
    ibo = GenBO(name, GL_ELEMENT_ARRAY_BUFFER, indices, false);
}

void Surface::Render(Shader *sh) {
    LOBSTER_FRAME_PROFILE_GPU;
    sh->SetTextures(textures);
    GL_CALL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo));
    GL_CALL(glDrawElements(GetPrimitive(prim), (GLsizei)numidx, GL_UNSIGNED_INT, 0));
}

Surface::~Surface() {
    GL_CALL(glDeleteBuffers(1, (GLuint *)&ibo));
}

// Points the bound vertex array's attributes at this format in the bound buffer, and takes the
// bounds of any vertices given.
static void SetAttribs(string_view fmt, size_t vertsize, const void *verts, size_t nverts,
                       float3 &vmin, float3 &vmax) {
    size_t offset = 0;
    size_t tc = 0;
    for (auto attr : fmt) {
        switch (attr) {
            #define SETATTRIB(idx, comps, type, norm, size) \
                GL_CALL(glEnableVertexAttribArray(idx)); \
                GL_CALL(glVertexAttribPointer(idx, comps, type, norm, (GLsizei)vertsize, (void *)offset)); \
                offset += size; \
                break;
            case 'P': {
                for (size_t i = 0; i < nverts; i++) {
                    auto p = (float3 *)(vertsize * i + offset + (char *)verts);
                    vmin = geom::min(vmin, *p);
                    vmax = geom::max(vmax, *p);
                }
                SETATTRIB(VATRR_POS, 3, GL_FLOAT, false, 12)
            }
            case 'p': {
                for (size_t i = 0; i < nverts; i++) {
                    auto p = (float2 *)(vertsize * i + offset + (char *)verts);
                    vmin = geom::min(vmin, float3(*p, 0.0f));
                    vmax = geom::max(vmax, float3(*p, 0.0f));
                }
                SETATTRIB(VATRR_POS, 2, GL_FLOAT, false, 8)
            }
            case 'N':
                SETATTRIB(VATRR_NOR, 3, GL_FLOAT, false, 12)
            case 'n':
                SETATTRIB(VATRR_NOR, 2, GL_FLOAT, false, 8)
            case 'C':
                SETATTRIB(VATRR_COL, 4, GL_UNSIGNED_BYTE, true, 4)
            case 'W':
                SETATTRIB(VATRR_WEI, 4, GL_UNSIGNED_BYTE, true, 4)
            case 'I':
                SETATTRIB(VATRR_IDX, 4, GL_UNSIGNED_BYTE, false, 4)
            case 'T': {
                auto attr = tc++ ? VATRR_TC2 : VATRR_TC1;
                SETATTRIB(attr, 2, GL_FLOAT, false, 8)
            }
            default:
                LOG_ERROR("unknown attribute type: ", string() + attr);
                assert(false);
        }
    }
}

void Geometry::Init(string_view name, const void *verts) {
    vbo = GenBO_(name, GL_ARRAY_BUFFER, vertsize * nverts, verts, false);
    GL_CALL(glBindBuffer(GL_ARRAY_BUFFER, vbo));
    GL_CALL(glGenVertexArrays(1, (GLuint *)&vao));
    GL_CALL(glBindVertexArray(vao));
    SetAttribs(fmt, vertsize, verts, nverts, vmin, vmax);
    GL_CALL(glBindVertexArray(0));
}

void Geometry::RenderSetup() {
    GL_CALL(glBindVertexArray(vao));
}

Geometry::~Geometry() {
    GL_CALL(glDeleteBuffers(1, (GLuint *)&vbo));
    GL_CALL(glDeleteVertexArrays(1, (GLuint *)&vao));
}

void BindAsSSBO(Shader *sh, string_view_nt name, int id) {
    #ifndef PLATFORM_WINNIX
        (void)sh;
        (void)name;
    #else
        BufferObject tmp(id, GL_SHADER_STORAGE_BUFFER, 0, false);
        BindBufferObject(sh, &tmp, name);
    #endif
}

void Mesh::Render(Shader *sh, bool set_shader) {
    if (prim == PRIM_POINT) SetPointSprite(pointsize);
    if (set_shader) sh->Set();
    if (sh->bones_i >= 0 && numbones && numframes) {
        auto blend_frame = [this](float fr, float3x4 *out) {
            int frame1 = ffloor<int>(fr);
            int frame2 = frame1 + 1;
            float frameoffset = fr - frame1;
            float3x4 *mat1 = &mats[(frame1 % numframes) * numbones],
                     *mat2 = &mats[(frame2 % numframes) * numbones];
            for(int i = 0; i < numbones; i++) out[i] = mix(mat1[i], mat2[i], frameoffset);
        };

        auto outframe = new float3x4[numbones * 2];
        blend_frame(anim_frame1, outframe);
        if (anim_frame2 >= 0.0) {
            // Blend two animations
            blend_frame(anim_frame2, outframe + numbones);
            for(int i = 0; i < numbones; i++) {
                outframe[i] = mix(outframe[i], outframe[i + numbones], anim_blending);
            }
        }
        sh->SetAnim(outframe, numbones);
        delete[] outframe;
    }
    geom->RenderSetup();
    if (surfs.size()) {
        for (auto s : surfs) s->Render(sh);
    } else {
        GL_CALL(glDrawArrays(GetPrimitive(prim), 0, (GLsizei)geom->nverts));
    }
}

Mesh::~Mesh() {
    delete geom;
    for (auto s : surfs) delete s;
    if (mats) delete[] mats;
}

bool Geometry::WritePLY(string &s, size_t nindices) {
    #ifndef PLATFORM_ES3
    s += cat("ply\n"
             "format binary_little_endian 1.0\n"
             "element vertex ", nverts, "\n");
    for (auto fc : fmt) {
        switch (fc) {
            case 'P': s += "property float x\nproperty float y\nproperty float z\n"; break;
            case 'p': s += "property float x\nproperty float y\n"; break;
            case 'N': s += "property float nx\nproperty float ny\nproperty float nz\n"; break;
            case 'n': s += "property float nx\nproperty float ny\n"; break;
            case 'T': s += "property float u\nproperty float v\n"; break;
            case 'C': s += "property uchar red\nproperty uchar green\n"
                           "property uchar blue\nproperty uchar alpha\n"; break;
            case 'W': s += "property uchar wa\nproperty uchar wb\n"
                           "property uchar wc\nproperty uchar wd\n"; break;
            case 'I': s += "property uchar ia\nproperty uchar ib\n"
                           "property uchar ic\nproperty uchar id\n"; break;
            default: assert(0);
        }
    }
    s += cat("element face ", nindices / 3, "\n"
             "property list int int vertex_index\n"
             "end_header\n");
    vector<uint8_t> vdata(nverts * vertsize);
    GL_CALL(glBindBuffer(GL_ARRAY_BUFFER, vbo));
    GL_CALL(glGetBufferSubData(GL_ARRAY_BUFFER, 0, vdata.size(), vdata.data()));
    s.insert(s.end(), vdata.begin(), vdata.end());
    return true;
    #else
    (void)s;
    (void)nindices;
	(void)vertsize;
    return false;
    #endif
}

void Surface::WritePLY(string &s) {
    #ifndef PLATFORM_ES3
    vector<int> idata(numidx / 3 * 4);
    GL_CALL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo));
    GL_CALL(glGetBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, numidx * sizeof(int), idata.data()));
    for (int i = (int)numidx - 3; i >= 0; i -= 3) {
        auto di = i / 3 * 4;
        idata[di + 3] = idata[i + 1];
        idata[di + 2] = idata[i + 2];  // we cull GL_FRONT
        idata[di + 1] = idata[i + 0];
        idata[di] = 3;
    }
    s.insert(s.end(), (char *)idata.data(), ((char *)idata.data()) + idata.size() * sizeof(int));
    #else
    (void)s;
    #endif
}

string Mesh::Save(string_view filename, ModelFormat format) {
    string err;
    switch (format) {
        case MF_PLY: {
            size_t nindices = 0;
            for (auto &surf : surfs) nindices += surf->numidx;
            string s;
            if (!geom->WritePLY(s, nindices)) {
                err = "encode geometry failed";
                break;
            }
            for (auto &surf : surfs) surf->WritePLY(s);
            if (!WriteFile(filename, true, s, false)) {
                err = "unable to write file to filesystem";
            }
            break;
        }
        case MF_IQM:
            err = SaveAsIQM(this, filename);
            break;
        default:
            err = "unsupported model format";
            break;
    }
    return err;
}

void SetPointSprite(float scale) {
    pointscale = scale * custompointscale;
    #ifdef PLATFORM_ES3
        // glEnable(GL_POINT_SPRITE_OES);
        // glTexEnvi(GL_POINT_SPRITE_OES, GL_COORD_REPLACE_OES, GL_TRUE);
    #else
        #ifndef __APPLE__
            // GL_CALL(glEnable(GL_POINT_SPRITE));
            // GL_CALL(glTexEnvi(GL_POINT_SPRITE, GL_COORD_REPLACE, GL_TRUE));
        #endif
        GL_CALL(glEnable(GL_VERTEX_PROGRAM_POINT_SIZE));
    #endif
}

// Buffers for vertices of one format, refilled for each draw, see RenderArrayStream.
struct StreamBuffers {
    int vbo = 0, ibo = 0, vao = 0;
};

// Per vertex format, the buffers made so far and the next one to use. Past the limit draws wrap
// around: refilling a buffer in use orphans its old storage, so it needs no sync.
static const size_t max_stream_buffers = 256;
static map<string, pair<vector<StreamBuffers>, size_t>, std::less<>> stream_pool;

void RenderArrayStream(Primitive prim, string_view fmt, size_t vertsize, const void *verts,
                       size_t nverts, span<int> ibuf) {
    LOBSTER_FRAME_PROFILE_GPU;
    auto it = stream_pool.find(fmt);
    if (it == stream_pool.end())
        it = stream_pool.emplace(string(fmt), make_pair(vector<StreamBuffers>(), 0)).first;
    auto &[bufs, next] = it->second;
    if (next == max_stream_buffers) next = 0;
    if (next == bufs.size()) {
        StreamBuffers sb;
        GL_CALL(glGenBuffers(1, (GLuint *)&sb.vbo));
        GL_CALL(glGenBuffers(1, (GLuint *)&sb.ibo));
        GL_CALL(glGenVertexArrays(1, (GLuint *)&sb.vao));
        GL_CALL(glBindVertexArray(sb.vao));
        GL_CALL(glBindBuffer(GL_ARRAY_BUFFER, sb.vbo));
        float3 vmin = float3_0, vmax = float3_0;
        SetAttribs(fmt, vertsize, nullptr, 0, vmin, vmax);
        bufs.push_back(sb);
    }
    auto &sb = bufs[next++];
    GL_CALL(glBindVertexArray(sb.vao));
    GL_CALL(glBindBuffer(GL_ARRAY_BUFFER, sb.vbo));
    GL_CALL(glBufferData(GL_ARRAY_BUFFER, vertsize * nverts, verts, GL_STREAM_DRAW));
    auto glprim = GetPrimitive(prim);
    if (ibuf.empty()) {
        GL_CALL(glDrawArrays(glprim, 0, (GLsizei)nverts));
    } else {
        GL_CALL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sb.ibo));
        GL_CALL(glBufferData(GL_ELEMENT_ARRAY_BUFFER, ibuf.size_bytes(), ibuf.data(),
                             GL_STREAM_DRAW));
        GL_CALL(glDrawElements(glprim, (GLsizei)ibuf.size(), GL_UNSIGNED_INT, 0));
    }
}

void ResetStreamBuffers() {
    for (auto &[fmt, pool] : stream_pool) pool.second = 0;
}

void FreeStreamBuffers() {
    for (auto &[fmt, pool] : stream_pool) {
        for (auto &sb : pool.first) {
            GL_CALL(glDeleteBuffers(1, (GLuint *)&sb.vbo));
            GL_CALL(glDeleteBuffers(1, (GLuint *)&sb.ibo));
            GL_CALL(glDeleteVertexArrays(1, (GLuint *)&sb.vao));
        }
    }
    stream_pool.clear();
}

void RenderArray(Primitive prim, Geometry *geom, int ibo, size_t tcount) {
    LOBSTER_FRAME_PROFILE_GPU;
    GLenum glprim = GetPrimitive(prim);
    geom->RenderSetup();
    if (ibo) {
        GL_CALL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)ibo));
        GL_CALL(glDrawElements(glprim, (GLsizei)tcount, GL_UNSIGNED_INT, 0));
    } else {
        GL_CALL(glDrawArrays(glprim, 0, (GLsizei)geom->nverts));
    }
}

void GeometryCache::RenderUnitSquare(Shader *sh, Primitive prim, bool centered) {
    if (!quadgeom[centered]) {
        static SpriteVert vb_square[4] = {
            SpriteVert{ float2(0, 0), float2(0, 0) },
            SpriteVert{ float2(0, 1), float2(0, 1) },
            SpriteVert{ float2(1, 1), float2(1, 1) },
            SpriteVert{ float2(1, 0), float2(1, 0) },
        };
        static SpriteVert vb_square_centered[4] = {
            SpriteVert{ float2(-1, -1), float2(0, 0) },
            SpriteVert{ float2(-1,  1), float2(0, 1) },
            SpriteVert{ float2( 1,  1), float2(1, 1) },
            SpriteVert{ float2( 1, -1), float2(1, 0) },
        };
        quadgeom[centered] =
            new Geometry("RenderUnitSquare", span(centered ? vb_square_centered : vb_square, 4), "pT");
    }
    sh->Set();
    RenderArray(prim, quadgeom[centered]);
}

void GeometryCache::RenderQuad(Shader *sh, Primitive prim, bool centered, const float4x4 &trans) {
    Transform(trans, [&]() { RenderUnitSquare(sh, prim, centered); });
}

void GeometryCache::RenderLine2D(Shader *sh, Primitive prim, const float3 &v1, const float3 &v2,
                                 float thickness) {
    auto v = (v2 - v1) / 2;
    auto len = length(v);
    auto vnorm = v / len;
    auto trans = translation(v1 + v) *
                 rotationZ(vnorm.xy()) *
                 float4x4(float4(len, thickness / 2, 1, 1));
    RenderQuad(sh, prim, true, trans);
}

void GeometryCache::RenderLine3D(Shader *sh, const float3 &v1, const float3 &v2,
                                 const float3 &/*campos*/, float thickness) {
    CullFace(false);  // An exception in 3d mode.
    // FIXME: need to rotate the line also to make it face the camera.
    //auto camvec = normalize(campos - (v1 + v2) / 2);
    auto v = v2 - v1;
    auto vq = quatfromtwovectors(normalize(v), float3_x);
    //auto sq = quatfromtwovectors(camvec, float3_z);
    auto trans = translation((v1 + v2) / 2) *
                 float3x3to4x4(rotation(vq)) *  // FIXME: cheaper?
                 float4x4(float4(length(v) / 2, thickness, 1, 1));
    RenderQuad(sh, PRIM_FAN, true, trans);
    CullFace(true);
}

void GeometryCache::RenderUnitCube(Shader *sh, int inside) {
    struct cvert { float3 pos = float3_0; float3 normal = float3_0; float2 tc = float2_0; };
    if (!cube_geom[inside]) {
        static float3 normals[] = {
            float3(1, 0, 0), float3(-1,  0,  0),
            float3(0, 1, 0), float3( 0, -1,  0),
            float3(0, 0, 1), float3( 0,  0, -1),
        };
        static float2 tcs[] = { float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 1) };
        static const char *faces[6] = { "4576", "0231", "2673", "0154", "1375", "0462" };
        static int indices[2][6] = { { 0, 1, 3, 1, 2, 3 }, { 0, 3, 1, 1, 3, 2 } };
        vector<cvert> verts;
        vector<int> triangles;
        cvert vert;
        for (int n = 0; n < 6; n++) {
            auto face = faces[n];
            for (int i = 0; i < 6; i++) triangles.push_back(indices[inside][i] + (int)verts.size());
            for (int vn = 0; vn < 4; vn++) {
                for (int d = 0; d < 3; d++) {
                    vert.pos[d] = float((face[vn] & (1 << (2 - d))) != 0);
                }
                vert.normal = normals[n];
                vert.tc = tcs[vn];
                verts.push_back(vert);
            }
        }
        cube_geom[inside] = new Geometry("RenderUnitCube_verts", span(verts), "PNT");
        cube_ibo[inside] =
            GenBO("RenderUnitCube_idxs", GL_ELEMENT_ARRAY_BUFFER, span(triangles), false);
    }
    sh->Set();
    RenderArray(PRIM_TRIS, cube_geom[inside], cube_ibo[inside], 36);
}

void GeometryCache::RenderRoundedRectangle(Shader *sh, Primitive prim, int segments, float2 size, float corner_ratio) {
    assert(segments >= 3);
    // Use plain floats, as the float2::operator< does not work well with std::map
    auto &geom = roundedboxvbos[{ segments, size.x, size.y, corner_ratio }];
    if (!geom) {
        vector<float3> vbuf;
        vbuf.reserve(segments);
        float step = PI_F * 2 / segments;
        auto aratio = size.x > size.y ? float2(corner_ratio * size.y / size.x, corner_ratio)
                                      : float2(corner_ratio, corner_ratio * size.x / size.y);
        for (int i = 0; i < segments; i++) {
            // + 1 to reduce "aliasing" from exact 0 / 90 degrees points
            auto xy = float2(sinf(i * step + 1), cosf(i * step + 1)) * aratio;
            xy += (1.0f - aratio) * sign(xy);
            xy *= 0.5f;
            xy += 0.5f;
            xy *= size;
            vbuf.push_back(float3(xy, 0));
        }
        geom = new Geometry("RenderRoundedRectangle", span(vbuf), "P");
    }
    sh->Set();
    RenderArray(prim, geom);
}

void GeometryCache::RenderRoundedRectangleBorder(Shader *sh, int segments, float2 size, float corner_ratio, float border_thickness_pix) {
    assert(segments >= 3);
    // Use plain floats, as the float2::operator< does not work well with std::map
    auto &vibo = roundedboxbordervbos[{ segments, size.x, size.y, corner_ratio, border_thickness_pix }];
    auto nverts = segments * 2;
    auto nindices = segments * 6;
    if (!vibo.first) {
        vector<float3> vbuf;
        vbuf.reserve(nverts);
        vector<int> ibuf;
        ibuf.reserve(nindices);
        float step = PI_F * 2 / segments;
        float border_thickness = border_thickness_pix / min(size.x, size.y);
        float corner_ratio_inner = corner_ratio - border_thickness;
        auto aratio = size.x > size.y
            ? float2(corner_ratio * size.y / size.x, corner_ratio)
            : float2(corner_ratio, corner_ratio * size.x / size.y);
        auto aratio_inner = size.x > size.y
            ? float2(corner_ratio_inner * size.y / size.x, corner_ratio_inner)
            : float2(corner_ratio_inner, corner_ratio_inner * size.x / size.y);
        for (int i = 0; i < segments; i++) {
            // + 1 to reduce "aliasing" from exact 0 / 90 degrees points
            auto circ = float2(sinf(i * step + 1), cosf(i * step + 1));
            auto xy = circ * aratio;
            xy += (1.0f - aratio) * sign(xy);
            xy *= 0.5f;
            xy += 0.5f;
            xy *= size;
            auto xy_inner = circ * aratio_inner;
            xy_inner += (1.0f - aratio_inner) * sign(xy_inner);
            xy_inner *= 0.5f;
            xy_inner *= size - border_thickness * min(size.x, size.y) * 2;
            xy_inner += size * 0.5f;
            vbuf.push_back(float3(xy, 0));
            vbuf.push_back(float3(xy_inner, 0));
            ibuf.push_back(i * 2 + 0);
            ibuf.push_back(((i + 1) * 2 + 0) % nverts);
            ibuf.push_back(i * 2 + 1);
            ibuf.push_back(i * 2 + 1);
            ibuf.push_back(((i + 1) * 2 + 1) % nverts);
            ibuf.push_back(((i + 1) * 2 + 0) % nverts);
        }
        vibo.first = new Geometry("RenderRoundedRectangleBorder_verts", span(vbuf), "P");
        vibo.second = GenBO("RenderRoundedRectangleBorder_idxs", GL_ELEMENT_ARRAY_BUFFER,
                            span(ibuf), false);
    }
    sh->Set();
    RenderArray(PRIM_TRIS, vibo.first, vibo.second, nindices);
}

void GeometryCache::RenderCircle(Shader *sh, Primitive prim, int segments, float radius) {
    assert(segments >= 3);
    auto &geom = circlevbos[segments];
    if (!geom) {
        vector<float3> vbuf;
        vbuf.reserve(segments);
        float step = PI_F * 2 / segments;
        for (int i = 0; i < segments; i++) {
            // + 1 to reduce "aliasing" from exact 0 / 90 degrees points
            vbuf.push_back(float3(sinf(i * step + 1),
                                  cosf(i * step + 1), 0));
        }
        geom = new Geometry("RenderCircle", span(vbuf), "P");
    }
    Transform(float4x4(float4(float2_1 * radius, 1)), [&]() {
        sh->Set();
        RenderArray(prim, geom);
    });
}

void GeometryCache::RenderOpenCircle(Shader *sh, int segments, float radius, float thickness) {
    assert(segments >= 3);
    auto &vibo = opencirclevbos[{ segments, thickness }];
    auto nverts = segments * 2;
    auto nindices = segments * 6;
    if (!vibo.first) {
        vector<float3> vbuf;
        vbuf.reserve(nverts);
        vector<int> ibuf;
        ibuf.reserve(nindices);
        float step = PI_F * 2 / segments;
        float inner = 1 - thickness;
        for (int i = 0; i < segments; i++) {
            // + 1 to reduce "aliasing" from exact 0 / 90 degrees points
            float x = sinf(i * step + 1);
            float y = cosf(i * step + 1);
            vbuf.push_back(float3(x, y, 0));
            vbuf.push_back(float3(x * inner, y * inner, 0));
            ibuf.push_back(i * 2 + 0);
            ibuf.push_back(((i + 1) * 2 + 0) % nverts);
            ibuf.push_back(i * 2 + 1);
            ibuf.push_back(i * 2 + 1);
            ibuf.push_back(((i + 1) * 2 + 1) % nverts);
            ibuf.push_back(((i + 1) * 2 + 0) % nverts);
        }
        vibo.first = new Geometry("RenderOpenCircle_verts", span(vbuf), "P");
        vibo.second = GenBO("RenderOpenCircle_idxs", GL_ELEMENT_ARRAY_BUFFER, span(ibuf), false);
    }
    Transform(float4x4(float4(float2_1 * radius, 1)), [&]() {
        sh->Set();
        RenderArray(PRIM_TRIS, vibo.first, vibo.second, nindices);
    });
}

GeometryCache::~GeometryCache() {
    for (int i = 0; i < 2; i++) {
        delete quadgeom[i];
        delete cube_geom[i];
        if (cube_ibo[i]) DeleteBO(cube_ibo[i]);
    }
    for (auto &p : circlevbos) delete p.second;
    for (auto &p : opencirclevbos) delete p.second.first;
    for (auto &p : roundedboxvbos) delete p.second;
    for (auto &p : roundedboxbordervbos) delete p.second.first;
}
