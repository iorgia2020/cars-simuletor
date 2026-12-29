#include "people/People.h"
#include "core/Files.h"
#include "core/Log.h"
#include "render/Renderer.h"
#include <cstring>
#include <meshoptimizer.h>

namespace gcs {

namespace {
struct Reader {
    const Bytes& b;
    size_t at = 0;
    template <class T> T get() {
        T v{};
        if (at + sizeof(T) > b.size()) fatal("data/people/people.bin is damaged. Unpack the whole folder of the game again.");
        std::memcpy(&v, b.data() + at, sizeof(T));
        at += sizeof(T);
        return v;
    }
    std::string name() {
        char c[33] = {};
        for (int i = 0; i < 32; i++) c[i] = get<char>();
        return c;
    }
    const uint8_t* block(size_t bytes) {
        if (at + bytes > b.size()) fatal("data/people/people.bin is damaged. Unpack the whole folder of the game again.");
        const uint8_t* p = b.data() + at;
        at += bytes;
        return p;
    }
};
Quat arc(Vec3 a, Vec3 b) { // shortest turn from one direction to the other
    a = normalize(a), b = normalize(b);
    const float d = dot(a, b);
    if (d < -0.9999f) return axisAngle(std::fabs(a.x) < 0.8f ? cross(a, {1, 0, 0}) : cross(a, {0, 1, 0}), kPi);
    const Vec3 c = cross(a, b);
    return normalize(Quat{c.x, c.y, c.z, 1 + d});
}
Mat4 rows(const float* f) { // 3 x 4 numbers, row by row
    Mat4 m;
    m.c[0] = {f[0], f[4], f[8], 0}, m.c[1] = {f[1], f[5], f[9], 0}, m.c[2] = {f[2], f[6], f[10], 0}, m.c[3] = {f[3], f[7], f[11], 1};
    return m;
}
} // namespace

void PeopleData::load() {
    Bytes b;
    if (!files::read(files::data("people/people.bin"), b)) fatal("data/people/people.bin is missing. Unpack the whole folder of the game again.");
    Reader r{b};
    if (std::memcmp(r.block(4), "GCPE", 4) != 0 || r.get<uint32_t>() != 2) fatal("data/people/people.bin is damaged. Unpack the whole folder of the game again.");
    m_bones = int(r.get<uint32_t>());
    const uint32_t people = r.get<uint32_t>(), moves = r.get<uint32_t>();
    if (m_bones + kFaceParts > kMostBones) fatal("data/people/people.bin belongs to another version of the game.");
    for (int i = 0; i < m_bones; i++) m_name[i] = r.name(), m_parent[i] = r.get<int32_t>();
    for (uint32_t k = 0; k < people; k++) {
        Person p;
        p.name = r.name();
        const uint32_t nv = r.get<uint32_t>(), ni = r.get<uint32_t>();
        for (uint32_t& c : p.counts) c = r.get<uint32_t>();
        for (Vec3& v : p.pivot) v = r.get<Vec3>();
        for (int i = 0; i < m_bones; i++) p.rest[i] = r.get<Vec3>();
        for (int i = 0; i < m_bones; i++) {
            float f[12];
            std::memcpy(f, r.block(sizeof f), sizeof f);
            p.inverse[i] = rows(f);
        }
        p.vertices.resize(nv);
        std::memcpy(p.vertices.data(), r.block(size_t(nv) * sizeof(Vertex)), size_t(nv) * sizeof(Vertex));
        p.indices.resize(ni);
        std::memcpy(p.indices.data(), r.block(size_t(ni) * 4), size_t(ni) * 4);
        m_people.push_back(std::move(p));
    }
    for (uint32_t k = 0; k < moves; k++) {
        Move m;
        m.name = r.name();
        m.pictures = int(r.get<uint32_t>());
        m.seconds = r.get<float>();
        m.speed = r.get<float>();
        m.loop = r.get<uint32_t>() != 0;
        for (int i = 0; i < m.pictures; i++) m.root.push_back(r.get<Vec3>());
        const size_t n = size_t(m.pictures) * size_t(m_bones);
        const uint8_t* q = r.block(n * 8);
        m.turn.resize(n);
        for (size_t i = 0; i < n; i++) {
            int16_t v[4];
            std::memcpy(v, q + i * 8, 8);
            m.turn[i] = normalize(Quat{float(v[0]), float(v[1]), float(v[2]), float(v[3])});
        }
        m_moves.push_back(std::move(m));
    }
    for (Person& p : m_people) p.size = p.rest[0].y / m_moves[size_t(move("idle"))].root[0].y; // the movements were recorded with other legs
    for (int i = 0; i < m_bones; i++) m_rightArm[i] = m_name[i] == "Bip01 R Clavicle" || (m_parent[i] >= 0 && m_rightArm[m_parent[i]]);
    log::info("people: %d models, %d movements, %d bones", int(people), int(moves), m_bones);
}

int PeopleData::person(const std::string& name) const {
    for (size_t i = 0; i < m_people.size(); i++)
        if (m_people[i].name == name) return int(i);
    fatal("data/people/people.bin has no person called " + name);
}
int PeopleData::move(const std::string& name) const {
    for (size_t i = 0; i < m_moves.size(); i++)
        if (m_moves[i].name == name) return int(i);
    fatal("data/people/people.bin has no movement called " + name);
}
int PeopleData::bone(const char* name) const {
    for (int i = 0; i < m_bones; i++)
        if (m_name[i] == name) return i;
    return 0;
}

void PeopleData::sample(int which, float seconds, Pose& out) const {
    const Move& m = m_moves[size_t(which)];
    float t = seconds / std::max(m.seconds, 0.01f);
    t = m.loop ? t - std::floor(t) : saturate(t);
    const float at = t * float(m.pictures - 1);
    const int a = std::min(int(at), m.pictures - 1), b = std::min(a + 1, m.pictures - 1);
    const float f = at - float(a);
    out.root = lerp(m.root[size_t(a)], m.root[size_t(b)], f);
    const Quat *p = &m.turn[size_t(a * m_bones)], *q = &m.turn[size_t(b * m_bones)];
    for (int i = 0; i < m_bones; i++) out.turn[i] = nlerp(p[i], q[i], f);
}

bool isWoman(const PeopleData& data, int person) {
    const std::string& n = data.person(person).name;
    for (const char* w : {"woman", "saleswoman", "rea", "sofia", "eleni", "marina", "katerina", "anna"})
        if (n == w) return true;
    return false;
}

void PeopleData::takeArm(Pose& to, const Pose& from, float weight) const {
    for (int i = 0; i < m_bones; i++) {
        const float w = m_rightArm[i] ? weight : (m_name[i] == "Bip01 Neck" || m_name[i] == "Bip01 Head" ? weight * 0.55f : 0.0f);
        if (w > 0) to.turn[i] = nlerp(to.turn[i], from.turn[i], w);
    }
}

void PeopleData::blend(Pose& a, const Pose& b, float t, int bones) {
    if (t <= 0) return;
    a.root = lerp(a.root, b.root, t);
    for (int i = 0; i < bones; i++) a.turn[i] = nlerp(a.turn[i], b.turn[i], t);
}

void PeopleData::place(int person, const Pose& p, Placed& out) const {
    const Person& q = m_people[size_t(person)];
    for (int i = 0; i < m_bones; i++) {
        const int above = m_parent[i];
        if (above < 0) out.turn[i] = p.turn[i], out.at[i] = p.root;
        else out.turn[i] = out.turn[above] * p.turn[i], out.at[i] = out.at[above] + rotate(out.turn[above], q.rest[i]);
    }
}

void PeopleData::turnTo(int person, Pose& p, int b, Quat world, float weight) const {
    Placed q;
    place(person, p, q);
    const Quat own = m_parent[b] < 0 ? world : conjugate(q.turn[m_parent[b]]) * world;
    p.turn[b] = nlerp(p.turn[b], own, weight);
}

void PeopleData::reach(int person, Pose& p, Limb limb, Vec3 target, Vec3 pole, float weight) const {
    if (weight <= 0.001f) return;
    static const char* const names[4][3] = {{"Bip01 L UpperArm", "Bip01 L Forearm", "Bip01 L Hand"}, {"Bip01 R UpperArm", "Bip01 R Forearm", "Bip01 R Hand"}, {"Bip01 L Thigh", "Bip01 L Calf", "Bip01 L Foot"}, {"Bip01 R Thigh", "Bip01 R Calf", "Bip01 R Foot"}};
    const int up = bone(names[int(limb)][0]), low = bone(names[int(limb)][1]), end = bone(names[int(limb)][2]);
    Placed q;
    place(person, p, q);
    const Vec3 s = q.at[up], e = q.at[low], h = q.at[end];
    const float a = length(e - s), b = length(h - e);
    Vec3 way = target - s;
    const float d = clamp(length(way), std::fabs(a - b) + 0.01f, (a + b) * 0.998f);
    way = normalize(way);
    Vec3 side = pole - way * dot(pole, way);
    side = normalize(side);
    const float c = clamp((a * a + d * d - b * b) / (2 * a * d), -1, 1);
    const Vec3 elbow = s + way * (a * c) + side * (a * std::sqrt(std::max(1 - c * c, 0.0f))), hand = s + way * d;
    const Quat turnUp = arc(e - s, elbow - s) * q.turn[up];
    const Quat upper = conjugate(q.turn[m_parent[up]]) * turnUp;
    const Quat lowNow = turnUp * p.turn[low];
    const Vec3 handNow = rotate(lowNow, m_people[size_t(person)].rest[end]);
    const Quat turnLow = arc(handNow, hand - elbow) * lowNow;
    p.turn[low] = nlerp(p.turn[low], conjugate(turnUp) * turnLow, weight);
    p.turn[up] = nlerp(p.turn[up], upper, weight);
}

void PeopleData::curl(Pose& p, bool left, float angle) const {
    for (int f = 1; f <= 4; f++)
        for (const char* k : {"", "1", "2"}) {
            const std::string n = std::string("Bip01 ") + (left ? "L" : "R") + " Finger" + std::to_string(f) + k;
            p.turn[bone(n.c_str())] = axisAngle({0, 0, 1}, k[0] ? angle * 1.05f : angle * 0.85f);
        }
}

// ------------------------------------------------------------ picture
void PeopleRenderer::init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, GeometryPool& geometry, const PeopleData& data) {
    m_device = &device, m_pipelines = &pipelines, m_geometry = &geometry, m_data = &data;
    for (int i = 0; i < data.people(); i++) {
        const std::string n = "person_" + data.person(i).name;
        for (const char* t : {"_body_a", "_body_n", "_head_a", "_head_n"}) m_textures.push_back(assets.texture(n + t));
        m_textures.push_back(data.person(i).counts[2] ? assets.texture(n + "_hair_a") : m_textures.back());
    }
    PipelineDesc d;
    d.vs = "person_vs", d.ps = "person_ps";
    d.targets = Renderer::surfaceFormats();
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.vertices = VertexKind::Mesh;
    m_solid = pipelines.graphics("people", d);
    d.twoSided = true;
    m_head = pipelines.graphics("hair of people", d);
    d.vs = "personshadow_vs", d.ps = nullptr;
    d.targets.clear();
    d.clampDepth = true;
    d.slopeBias = -1.5f;
    m_shadow = pipelines.graphics("people, shadow", d);
}

// A flat dark box in the hand that holds it at the ear: found from the movement "phone_talk"
MeshRange PeopleRenderer::makePhone(int person) const {
    const PeopleData::Person& p = m_data->person(person);
    Pose pose;
    m_data->sample(m_data->move("phone_talk"), 2, pose);
    Placed q;
    m_data->place(person, pose, q);
    const int hand = m_data->bone("Bip01 R Hand"), head = m_data->bone("Bip01 Head");
    const Vec3 eyes = (p.pivot[int(FacePart::EyeLeft)] + p.pivot[int(FacePart::EyeRight)]) * 0.5f;
    const Mat4 skull = toMatrix(q.turn[head], q.at[head]) * p.inverse[head];
    const Vec3 ear = transformPoint(skull, eyes + Vec3{0.078f, -0.005f, 0.085f}), mouth = transformPoint(skull, eyes + Vec3{0.045f, -0.085f, 0.0f});
    const Vec3 fingers = rotate(q.turn[hand], {1, 0, 0}), palm = q.at[hand] + fingers * 0.085f;
    Vec3 n = ear - palm;
    n = normalize(n - fingers * dot(n, fingers));
    Vec3 l = mouth - ear;
    l = normalize(l - n * dot(l, n));
    const Vec3 w = cross(n, l), centre = palm + n * 0.030f;
    const Mat4 back = inverseAffine(toMatrix(q.turn[hand], q.at[hand]) * p.inverse[hand]);
    std::vector<Vertex> v;
    std::vector<uint32_t> index;
    auto face = [&](Vec3 out, Vec3 a, Vec3 b) { // half sizes
        const uint32_t first = uint32_t(v.size());
        const Vec3 normal = normalize(transformDir(back, cross(a, b)));
        for (const auto& [i, j] : {std::pair{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}}) {
            const Vec3 at = transformPoint(back, centre + out + a * i + b * j);
            Vertex q_{};
            q_.position[0] = at.x, q_.position[1] = at.y, q_.position[2] = at.z;
            packNormal(normal.x, normal.y, normal.z, q_.normal);
            q_.colour[0] = 255;
            q_.uv0[0] = 0.60f, q_.uv0[1] = 0.93f; // black in the pictures of all heads
            q_.uv1[0] = float(hand), q_.uv1[1] = 64;
            v.push_back(q_);
        }
        for (const uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) index.push_back(first + k);
    };
    const Vec3 a = w * 0.036f, b = l * 0.074f, c = n * 0.0045f;
    face(c, a, b), face(c * -1.0f, b, a), face(a, b, c), face(a * -1.0f, c, b), face(b, c, a), face(b * -1.0f, a, c);
    return m_geometry->add(v.data(), uint32_t(v.size()), index.data(), uint32_t(index.size()));
}

void PeopleRenderer::upload() {
    if (m_uploaded) return;
    for (int i = 0; i < m_data->people(); i++) {
        const PeopleData::Person& p = m_data->person(i);
        std::vector<uint32_t> all = p.indices;
        std::array<Part, 3 * (kLess + 1)> parts;
        static const float share[kLess] = {0.30f, 0.09f}, error[kLess] = {0.006f, 0.03f};
        uint32_t first = 0;
        for (size_t k = 0; k < 3; k++) {
            parts[k] = {first, p.counts[k]};
            for (size_t l = 0; l < size_t(kLess) && p.counts[k]; l++) {
                std::vector<uint32_t> less(p.counts[k]);
                const size_t want = std::max<size_t>(size_t(float(p.counts[k]) * share[l]) / 3 * 3, 180);
                less.resize(meshopt_simplify(less.data(), p.indices.data() + first, p.counts[k], p.vertices[0].position, p.vertices.size(), sizeof(Vertex), want, error[l], 0, nullptr));
                parts[k + 3 * (l + 1)] = {uint32_t(all.size()), uint32_t(less.size())};
                all.insert(all.end(), less.begin(), less.end());
            }
            first += p.counts[k];
        }
        m_parts.push_back(parts);
        m_phone.push_back(makePhone(i));
        m_mesh.push_back(m_geometry->add(p.vertices.data(), uint32_t(p.vertices.size()), all.data(), uint32_t(all.size())));
    }
    m_uploaded = true;
}

void PeopleRenderer::begin(bool cut) {
    m_frame++;
    m_cut = cut;
    std::erase_if(m_seen, [&](const auto& s) { return s.second.frame + 2 < m_frame; });
}

void PeopleRenderer::add(uint32_t number, const PersonView& v) {
    auto [it, fresh] = m_seen.try_emplace(number);
    Seen& s = it->second;
    const bool jump = fresh || m_cut || s.view.model != v.model || length(v.position - s.view.position) > 3;
    s.positionBefore = s.view.position, s.rotationBefore = s.view.rotation;
    std::memcpy(s.before, s.now, sizeof s.now);
    s.view = v;
    s.frame = m_frame;
    Placed q;
    m_data->place(v.model, v.pose, q);
    for (int i = 0; i < m_data->bones(); i++) s.now[i] = toMatrix(q.turn[i], q.at[i]) * m_data->person(v.model).inverse[i];
    Mat4 face[kFaceParts]; // these come after the bones and go with the head
    moveFace(v.face, m_data->person(v.model).pivot, face);
    const Mat4 head = s.now[m_data->bone("Bip01 Head")];
    for (int i = 0; i < kFaceParts; i++) s.now[m_data->bones() + i] = head * face[i];
    if (jump) {
        std::memcpy(s.before, s.now, sizeof s.now);
        s.positionBefore = v.position, s.rotationBefore = v.rotation;
    }
}

void PeopleRenderer::bind(const Seen& s, DVec3 origin, int part) {
    struct Constants { // must match cbuffer Person in shaders/person.hlsl
        Vec4 bone[kMostBones * 3], before[kMostBones * 3];
        uint32_t textures[4];
        Vec4 look; // light, headless
        Vec4 tint; // of the clothes
        Vec4 head;
    } c;
    const Mat4 tall = scaling({s.view.tall, s.view.tall, s.view.tall}), now = toMatrix(s.view.rotation, s.view.position - origin) * tall, was = toMatrix(s.rotationBefore, s.positionBefore - origin) * tall;
    for (int i = 0; i < m_data->bones() + kFaceParts; i++)
        for (int k = 0; k < 2; k++) {
            const Mat4 m = transpose(k ? was * s.before[i] : now * s.now[i]);
            for (int r = 0; r < 3; r++) (k ? c.before : c.bone)[i * 3 + r] = m.c[r];
        }
    const size_t t = size_t(s.view.model) * 5;
    c.textures[0] = m_textures[t + size_t(part == 0 ? 0 : (part == 1 ? 2 : 4))]->srv;
    c.textures[1] = m_textures[t + size_t(part == 0 ? 1 : 3)]->srv;
    c.textures[2] = uint32_t(part), c.textures[3] = uint32_t(m_data->bone("Bip01 Head"));
    c.look = {s.view.light, s.view.headless ? 1.0f : 0.0f, 0, 0};
    c.tint = Vec4(s.view.tint, 0);
    const Vec3 eyes = (m_data->person(s.view.model).pivot[int(FacePart::EyeLeft)] + m_data->person(s.view.model).pivot[int(FacePart::EyeRight)]) * 0.5f;
    c.head = Vec4(eyes + Vec3{0, 0.015f, 0.075f}, 0);
    m_device->setObject(&c, sizeof c);
}

MeshRange PeopleRenderer::range(const Seen& s, DVec3 origin, int part, bool shadow) const {
    const float far = length(s.view.position - origin) * (shadow ? 2.5f : 1.0f);
    const size_t level = far < 5 ? 0 : (far < 16 ? 1 : 2), k = size_t(part) + 3 * level;
    MeshRange r = m_mesh[size_t(s.view.model)];
    r.firstIndex += m_parts[size_t(s.view.model)][k].first, r.indices = m_parts[size_t(s.view.model)][k].count;
    return r;
}

void PeopleRenderer::draw(DVec3 origin, const Frustum* frustum) {
    if (m_seen.empty() || !m_uploaded) return;
    m_geometry->bind();
    for (int pass = 0; pass < 2; pass++) {
        m_pipelines->use(pass ? m_head : m_solid);
        for (const auto& [number, s] : m_seen) {
            if (s.frame != m_frame || (frustum && !frustum->sphere(s.view.position - origin + Vec3{0, 0.9f, 0}, 1.3f))) continue;
            const PeopleData::Person& p = m_data->person(s.view.model);
            for (int part = 0; part < 3; part++) {
                if (p.counts[part] && (part == 2) == (pass == 1)) {
                    bind(s, origin, part);
                    m_geometry->draw(range(s, origin, part, false));
                    if (part == 1 && s.view.phone) m_geometry->draw(m_phone[size_t(s.view.model)]);
                }
            }
        }
    }
}

void PeopleRenderer::drawShadow(DVec3 origin) {
    if (m_seen.empty() || !m_uploaded) return;
    m_geometry->bind();
    m_pipelines->use(m_shadow);
    for (const auto& [number, s] : m_seen) {
        if (s.frame != m_frame) continue;
        bind(s, origin, 0);
        for (int part = 0; part < 3; part++)
            if (m_data->person(s.view.model).counts[part]) m_geometry->draw(range(s, origin, part, true));
    }
}

} // namespace gcs
