#include "physics/PhysicsWorld.h"
#include "core/Log.h"
#include <cstdarg>

#include <Jolt/Jolt.h>
//
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/PhysicsMaterial.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

namespace gcs {

namespace {
constexpr JPH::ObjectLayer kLand = 0, kStructure = 1, kMoving = 2, kGuided = 3; // kGuided: other cars on their way

class GroundMaterial final : public JPH::PhysicsMaterial {
public:
    explicit GroundMaterial(Ground g) : ground(g) {}
    const char* GetDebugName() const override { return "ground"; }
    Ground ground;
};
const JPH::PhysicsMaterialList& materials() {
    static const JPH::PhysicsMaterialList list = [] {
        JPH::PhysicsMaterialList l;
        for (int i = 0; i < int(Ground::Count); i++) l.push_back(new GroundMaterial(Ground(i)));
        return l;
    }();
    return list;
}

class Layers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 4; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override { return JPH::BroadPhaseLayer(JPH::BroadPhaseLayer::Type(l)); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "layer"; }
#endif
};
class LayerFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override { return a == kMoving || b == JPH::BroadPhaseLayer(JPH::BroadPhaseLayer::Type(kMoving)); } // guided cars only meet moving bodies
};
class PairFilter final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override { return a == kMoving || b == kMoving; }
};
class NotTheCar final : public JPH::BroadPhaseLayerFilter {
public:
    explicit NotTheCar(bool structures) : m_structures(structures) {}
    bool ShouldCollide(JPH::BroadPhaseLayer l) const override {
        return l == JPH::BroadPhaseLayer(JPH::BroadPhaseLayer::Type(kStructure)) || (!m_structures && l == JPH::BroadPhaseLayer(JPH::BroadPhaseLayer::Type(kLand)));
    }

private:
    bool m_structures;
};

inline JPH::Vec3 jph(Vec3 v) { return JPH::Vec3(v.x, v.y, v.z); }
inline Vec3 own(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }

void trace(const char* text, ...) {
    char b[512];
    va_list a;
    va_start(a, text);
    vsnprintf(b, sizeof b, text, a);
    va_end(a);
    log::warn("physics: %s", b);
}
#ifdef JPH_ENABLE_ASSERTS
bool failed(const char* expression, const char* message, const char* file, JPH::uint line) {
    log::error("physics: %s %s (%s:%u)", expression, message ? message : "", file, line);
    return false;
}
#endif

struct Library { // started once, before the first shape is made
    Library() {
        JPH::RegisterDefaultAllocator();
        JPH::Trace = trace;
#ifdef JPH_ENABLE_ASSERTS
        JPH::AssertFailed = failed;
#endif
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    }
};
void startLibrary() { static Library library; }

class Listener final : public JPH::ContactListener {
public:
    Collision strongest;
    JPH::BodyID car;
    std::vector<uint32_t> hit; // other cars that were touched
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& s) override { note(a, b, m, s); }
    void OnContactPersisted(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& s) override { note(a, b, m, s); }

private:
    void note(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& s) {
        s.mCombinedFriction = 0.35f; // painted steel on stone
        s.mCombinedRestitution = 0.04f;
        for (const JPH::Body* o : {&a, &b}) {
            if (o->GetID() == car || o->GetMotionType() != JPH::EMotionType::Dynamic) continue;
            if (o->GetObjectLayer() == kGuided) hit.push_back(o->GetID().GetIndexAndSequenceNumber());
            else if ((o == &a ? b : a).GetMotionType() == JPH::EMotionType::Static) s.mCombinedFriction = 0.6f; // its tyres on the road
        }
        bool first = a.GetID() == car;
        if (!first && b.GetID() != car) return;
        const JPH::Body& body = first ? a : b;
        JPH::RVec3 p = m.GetWorldSpaceContactPointOn1(0);
        JPH::Vec3 v = body.GetPointVelocity(p), n = first ? m.mWorldSpaceNormal : -m.mWorldSpaceNormal; // away from the car
        float speed = v.Dot(n), slide = (v - n * speed).Length();
        if (speed > strongest.speed || slide * 0.1f > strongest.slide * 0.1f + strongest.speed) {
            strongest.speed = std::max(speed, strongest.speed);
            strongest.slide = std::max(slide, strongest.slide);
            strongest.normal = own(n);
            const JPH::uint count = m.mRelativeContactPointsOn1.size();
            JPH::Vec3 middle = JPH::Vec3::sZero(), farthest = JPH::Vec3::sZero();
            for (JPH::uint i = 0; i < count; i++) middle += JPH::Vec3(m.GetWorldSpaceContactPointOn1(i) - body.GetCenterOfMassPosition()) / float(count);
            for (JPH::uint i = 0; i < count; i++) {
                JPH::Vec3 d = JPH::Vec3(m.GetWorldSpaceContactPointOn1(i) - body.GetCenterOfMassPosition()) - middle;
                if (d.LengthSq() > farthest.LengthSq()) farthest = d;
            }
            strongest.place = own(middle);
            strongest.across = own(farthest);
        }
    }
};
} // namespace

struct PhysicsWorld::Shape {
    JPH::ShapeRefC shape;
};

struct PhysicsWorld::Data {
    JPH::TempAllocatorImpl memory{16 * 1024 * 1024};
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs};
    Layers layers;
    LayerFilter layerFilter;
    PairFilter pairFilter;
    Listener listener;
    JPH::PhysicsSystem system;
    JPH::BodyID car;
    JPH::Ref<JPH::CharacterVirtual> walker;
    std::vector<std::pair<uint32_t, Vec3>> vehicles; // body, centre of mass in the model
};

PhysicsWorld::PhysicsWorld() {
    startLibrary();
    m = std::make_unique<Data>();
    m->system.Init(1024, 0, 4096, 4096, m->layers, m->layerFilter, m->pairFilter);
    m->system.SetGravity(JPH::Vec3(0, -9.81f, 0));
    m->system.SetContactListener(&m->listener);
}

PhysicsWorld::~PhysicsWorld() {
    m->walker = nullptr;
    while (!m->vehicles.empty()) removeVehicle(m->vehicles.back().first);
    JPH::BodyInterface& b = m->system.GetBodyInterfaceNoLock();
    if (!m->car.IsInvalid()) {
        b.RemoveBody(m->car);
        b.DestroyBody(m->car);
    }
}

std::shared_ptr<PhysicsWorld::Shape> PhysicsWorld::makeShape(const GroundMesh& mesh) {
    startLibrary();
    JPH::VertexList v;
    v.reserve(mesh.points.size());
    for (Vec3 p : mesh.points) v.push_back(JPH::Float3(p.x, p.y, p.z));
    JPH::IndexedTriangleList t;
    t.reserve(mesh.indices.size() / 3);
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
        t.push_back(JPH::IndexedTriangle(mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2], mesh.ground.empty() ? 0 : mesh.ground[i / 3]));
    JPH::MeshShapeSettings s(std::move(v), std::move(t), materials());
    s.mBuildQuality = JPH::MeshShapeSettings::EBuildQuality::FavorBuildSpeed;
    JPH::ShapeSettings::ShapeResult r = s.Create();
    if (r.HasError()) {
        log::warn("physics: a square of the map has no collision shape: %s", r.GetError().c_str());
        return nullptr;
    }
    auto out = std::make_shared<Shape>();
    out->shape = r.Get();
    return out;
}

uint32_t PhysicsWorld::add(const std::shared_ptr<Shape>& shape, double x, double z, bool structure) {
    if (!shape) return UINT32_MAX;
    JPH::BodyCreationSettings s(shape->shape, JPH::RVec3(x, 0, z), JPH::Quat::sIdentity(), JPH::EMotionType::Static, structure ? kStructure : kLand);
    JPH::BodyID id = m->system.GetBodyInterfaceNoLock().CreateAndAddBody(s, JPH::EActivation::DontActivate);
    return id.GetIndexAndSequenceNumber();
}

void PhysicsWorld::remove(uint32_t body) {
    if (body == UINT32_MAX) return;
    JPH::BodyID id(body);
    JPH::BodyInterface& b = m->system.GetBodyInterfaceNoLock();
    b.RemoveBody(id);
    b.DestroyBody(id);
}

GroundHit PhysicsWorld::ray(DVec3 from, Vec3 way, bool onlyStructures) const {
    GroundHit h;
    JPH::RRayCast r(JPH::RVec3(from.x, from.y, from.z), jph(way));
    JPH::RayCastResult hit;
    if (!m->system.GetNarrowPhaseQueryNoLock().CastRay(r, hit, NotTheCar(onlyStructures))) return h;
    h.hit = true;
    h.distance = hit.mFraction * length(way);
    const JPH::Body* b = m->system.GetBodyLockInterfaceNoLock().TryGetBody(hit.mBodyID);
    if (!b) return h;
    JPH::Vec3 n = b->GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, r.GetPointOnRay(hit.mFraction));
    if (n.Dot(jph(way)) > 0) n = -n;
    h.normal = own(n);
    if (auto* g = static_cast<const GroundMaterial*>(b->GetShape()->GetMaterial(hit.mSubShapeID2)); g && g != static_cast<const JPH::PhysicsMaterial*>(JPH::PhysicsMaterial::sDefault.GetPtr())) h.ground = g->ground;
    return h;
}

void PhysicsWorld::createCar(const std::vector<std::vector<Vec3>>& hulls, float mass, Vec3 inertia) {
    JPH::StaticCompoundShapeSettings all;
    for (const auto& h : hulls) {
        JPH::Array<JPH::Vec3> points;
        for (Vec3 p : h) points.push_back(jph(p));
        all.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), new JPH::ConvexHullShapeSettings(points, 0.03f));
    }
    JPH::ShapeSettings::ShapeResult r = all.Create();
    if (r.HasError()) fatal(std::string("The collision shape of the car is damaged: ") + r.GetError().c_str());
    // The centre of mass is given by the car, not by its shape
    JPH::ShapeRefC shape = new JPH::OffsetCenterOfMassShape(r.Get(), -r.Get()->GetCenterOfMass());
    JPH::BodyCreationSettings s(shape, JPH::RVec3::sZero(), JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, kMoving);
    s.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
    s.mMassPropertiesOverride.mMass = mass;
    s.mMassPropertiesOverride.mInertia = JPH::Mat44::sScale(jph(inertia));
    s.mAllowSleeping = false;
    s.mLinearDamping = 0;
    s.mAngularDamping = 0;
    s.mMaxLinearVelocity = 200;
    s.mMotionQuality = JPH::EMotionQuality::LinearCast;
    if (!m->car.IsInvalid()) { // another car
        m->system.GetBodyInterfaceNoLock().RemoveBody(m->car);
        m->system.GetBodyInterfaceNoLock().DestroyBody(m->car);
    }
    m->car = m->system.GetBodyInterfaceNoLock().CreateAndAddBody(s, JPH::EActivation::Activate);
    m->listener.car = m->car;
}

void PhysicsWorld::placeCar(DVec3 p, Quat q, Vec3 velocity, Vec3 spin) {
    JPH::BodyInterface& b = m->system.GetBodyInterfaceNoLock();
    b.SetPositionAndRotation(m->car, JPH::RVec3(p.x, p.y, p.z), JPH::Quat(q.x, q.y, q.z, q.w).Normalized(), JPH::EActivation::Activate);
    b.SetLinearAndAngularVelocity(m->car, jph(velocity), jph(spin));
}

PhysicsWorld::Motion PhysicsWorld::car() const {
    Motion o;
    const JPH::Body* b = m->system.GetBodyLockInterfaceNoLock().TryGetBody(m->car);
    if (!b) return o;
    JPH::RVec3 p = b->GetCenterOfMassPosition();
    JPH::Quat q = b->GetRotation();
    o.position = {p.GetX(), p.GetY(), p.GetZ()};
    o.rotation = {q.GetX(), q.GetY(), q.GetZ(), q.GetW()};
    o.velocity = own(b->GetLinearVelocity());
    o.spin = own(b->GetAngularVelocity());
    return o;
}

uint32_t PhysicsWorld::addVehicle(Vec3 lo, Vec3 hi, Vec3 front, Vec3 rear, float radius) {
    const float w = front.x + 0.12f, belt = hi.y * 0.62f;
    const Vec3 centre{0, 0.52f, (front.z + rear.z) * 0.5f - 0.08f};
    JPH::StaticCompoundShapeSettings all;
    auto hull = [&](std::vector<Vec3> p) {
        JPH::Array<JPH::Vec3> q;
        for (Vec3 v : p) q.push_back(jph(v));
        all.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), new JPH::ConvexHullShapeSettings(q, 0.05f));
    };
    std::vector<Vec3> body, cabin;
    const float l = hi.z - lo.z;
    for (float x : {-1.0f, 1.0f}) {
        for (float y : {0.24f, belt}) {
            body.insert(body.end(), {{x * w, y, lo.z + 0.45f}, {x * w * 0.72f, y, lo.z + 0.05f}, {x * w, y, hi.z - 0.35f}, {x * w * 0.8f, y, hi.z - 0.04f}});
        }
        cabin.insert(cabin.end(), {{x * w * 0.92f, belt - 0.05f, lo.z + l * 0.27f}, {x * w * 0.92f, belt - 0.05f, hi.z - l * 0.08f}, {x * w * 0.70f, hi.y - 0.03f, lo.z + l * 0.44f}, {x * w * 0.70f, hi.y - 0.03f, hi.z - l * 0.17f}});
    }
    hull(body);
    hull(cabin);
    for (Vec3 p : {front, rear})
        for (float x : {-1.0f, 1.0f}) all.AddShape(JPH::Vec3(x * (w - radius * 0.5f), radius, p.z), JPH::Quat::sIdentity(), new JPH::SphereShapeSettings(radius));
    JPH::ShapeSettings::ShapeResult r = all.Create();
    if (r.HasError()) return UINT32_MAX;
    JPH::ShapeRefC shape = new JPH::OffsetCenterOfMassShape(r.Get(), jph(centre) - r.Get()->GetCenterOfMass());
    JPH::BodyCreationSettings s(shape, JPH::RVec3::sZero(), JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, kGuided);
    const float mass = 118 * l * w * 2 * hi.y;
    s.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
    s.mMassPropertiesOverride.mMass = mass;
    s.mMassPropertiesOverride.mInertia = JPH::Mat44::sScale(JPH::Vec3(1.25f, 1.4f, 0.36f) * mass);
    s.mAllowSleeping = false;
    s.mGravityFactor = 0;
    s.mLinearDamping = 0.02f;
    s.mAngularDamping = 0.25f;
    JPH::BodyID id = m->system.GetBodyInterfaceNoLock().CreateAndAddBody(s, JPH::EActivation::Activate);
    if (id.IsInvalid()) return UINT32_MAX;
    m->vehicles.push_back({id.GetIndexAndSequenceNumber(), centre});
    return id.GetIndexAndSequenceNumber();
}

void PhysicsWorld::guideVehicle(uint32_t body, DVec3 origin, Quat q, Vec3 velocity) {
    JPH::BodyInterface& b = m->system.GetBodyInterfaceNoLock();
    // The position is the one of the shape's origin, not of the centre of mass
    JPH::BodyID id(body);
    b.SetPositionAndRotation(id, JPH::RVec3(origin.x, origin.y, origin.z), JPH::Quat(q.x, q.y, q.z, q.w).Normalized(), JPH::EActivation::Activate);
    b.SetLinearAndAngularVelocity(id, jph(velocity), JPH::Vec3::sZero());
}

void PhysicsWorld::letGo(uint32_t body) {
    JPH::BodyInterface& b = m->system.GetBodyInterfaceNoLock();
    b.SetGravityFactor(JPH::BodyID(body), 1);
    b.SetObjectLayer(JPH::BodyID(body), kMoving);
    std::erase(m->listener.hit, body);
}

bool PhysicsWorld::vehicleWasHit(uint32_t body) const { return std::find(m->listener.hit.begin(), m->listener.hit.end(), body) != m->listener.hit.end(); }

PhysicsWorld::Motion PhysicsWorld::vehicle(uint32_t body) const {
    Motion o;
    const JPH::Body* b = m->system.GetBodyLockInterfaceNoLock().TryGetBody(JPH::BodyID(body));
    if (!b) return o;
    JPH::RVec3 p = b->GetCenterOfMassPosition();
    JPH::Quat q = b->GetRotation();
    o.position = {p.GetX(), p.GetY(), p.GetZ()};
    o.rotation = {q.GetX(), q.GetY(), q.GetZ(), q.GetW()};
    o.velocity = own(b->GetLinearVelocity());
    o.spin = own(b->GetAngularVelocity());
    return o;
}

Vec3 PhysicsWorld::vehicleCentre(uint32_t body) const {
    for (const auto& v : m->vehicles)
        if (v.first == body) return v.second;
    return {};
}

void PhysicsWorld::removeVehicle(uint32_t body) {
    remove(body);
    std::erase_if(m->vehicles, [&](const auto& v) { return v.first == body; });
    std::erase(m->listener.hit, body);
}

void PhysicsWorld::setCarMass(float mass) {
    JPH::BodyLockWrite lock(m->system.GetBodyLockInterfaceNoLock(), m->car);
    if (lock.Succeeded()) lock.GetBody().GetMotionProperties()->SetInverseMass(1 / mass);
}
void PhysicsWorld::push(Vec3 force, Vec3 torque) { m->system.GetBodyInterfaceNoLock().AddForceAndTorque(m->car, jph(force), jph(torque)); }

void PhysicsWorld::placeWalker(DVec3 p) {
    if (!m->walker) {
        const float radius = 0.27f, height = 1.78f;
        JPH::CharacterVirtualSettings s;
        s.mShape = new JPH::RotatedTranslatedShape(JPH::Vec3(0, height * 0.5f, 0), JPH::Quat::sIdentity(), new JPH::CapsuleShape(height * 0.5f - radius, radius));
        s.mMaxSlopeAngle = JPH::DegreesToRadians(50);
        s.mMass = 78;
        s.mMaxStrength = 90;
        s.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -radius);
        m->walker = new JPH::CharacterVirtual(&s, JPH::RVec3(p.x, p.y, p.z), JPH::Quat::sIdentity(), &m->system);
    }
    m->walker->SetPosition(JPH::RVec3(p.x, p.y, p.z));
    m->walker->SetLinearVelocity(JPH::Vec3::sZero());
}

PhysicsWorld::Walk PhysicsWorld::walk(Vec3 wanted, float dt) {
    Walk w;
    if (!m->walker) return w;
    JPH::CharacterVirtual& c = *m->walker;
    const bool ground = c.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    JPH::Vec3 v(wanted.x, 0, wanted.z);
    if (ground) v += c.GetGroundVelocity();
    else v += JPH::Vec3(0, std::max(c.GetLinearVelocity().GetY() - 9.81f * dt, -30.0f), 0);
    c.SetLinearVelocity(v);
    JPH::CharacterVirtual::ExtendedUpdateSettings s;
    s.mWalkStairsStepUp = JPH::Vec3(0, 0.38f, 0);
    s.mStickToFloorStepDown = JPH::Vec3(0, -0.45f, 0);
    const JPH::BroadPhaseLayerFilter everything;
    const JPH::ObjectLayerFilter all;
    c.ExtendedUpdate(dt, JPH::Vec3(0, -9.81f, 0), s, everything, all, {}, {}, m->memory);
    const JPH::RVec3 p = c.GetPosition();
    w.feet = {p.GetX(), p.GetY(), p.GetZ()};
    w.velocity = own(c.GetLinearVelocity());
    w.ground = c.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    return w;
}

void PhysicsWorld::removeWalker() { m->walker = nullptr; }

void PhysicsWorld::step(float dt) {
    m->listener.strongest = Collision();
    m->system.Update(dt, 1, &m->memory, &m->jobs);
    m_collision = m->listener.strongest;
}

} // namespace gcs
