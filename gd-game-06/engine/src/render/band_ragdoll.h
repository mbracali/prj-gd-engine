// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "data/havok.h"
#include "render/band_anim.h"

// The band's accessory bones (hair, coat tails, chains: the profile's
// accessory_bones, else Guitarist_accessory_bones, Bone_ACC_01..15) as GH3's Havok ragdoll moves them
// (docs/band.md "Accessory bones"). GH3 [C 821AFC08, 823FE8C8, 823FFC28]:
// the member's .rag bodies in a world with gravity (0, -9.8, 0) and the
// 4-iteration solver (tau 0.6, damping 1); the accessory bodies
// MOTION_STABILIZED_SPHERE_INERTIA with their constraint to the parent body
// in the world, every other body MOTION_KEYFRAMED (its constraint removed)
// and hard-keyframed each frame to the animated pose with 1 / frame time;
// the ragdoll's pose read back before the step (one frame behind), then
// hkConstraintUtils::checkAndFixConstraint(0.05, 0.8) over the constraints
// from the last until one is fixed; the accessory bones take the ragdoll's
// local transforms. gd06 re-implements the Havok parts it needs: rigid
// bodies (the .rag masses, centres of mass, sphere inertia, damping,
// velocity caps), the ball-socket / ragdoll (twist, cone, planes, angular
// friction) / limited hinge / prismatic constraints as velocity rows solved
// Gauss-Seidel in 4 sub-steps, at a fixed 60 Hz of song time (GH3's frame
// time on the 360 [I]) so the result does not depend on the frame rate.
// (GH3 steps the world once per frame by 1/60 s with 4 solver iterations
// [research r15 a]; the sub-steps stand in for the iterations: the rows here
// clamp each impulse on its own, without the accumulated impulses a
// multi-iteration solver needs.) The bodies live in the object's world
// (its rotation and translation), gravity fixed in it [r15 b].
// The accessory bodies collide with the keyframed body shapes (capsules,
// translated boxes, each grown by its convex radius) as the game's layer
// filter allows [research r13 a]: the profile's ragdoll_collision_group
// gives each body a layer (group i: 16 + i; none: 31), accessories (group
// 6) only meet the group-0 bones, never a body a constraint joins them to;
// non-penetration contact rows before the joints in every sub-step, with the
// .rag's restitution (sqrt(rA rB), approaching pairs only) and friction
// (sqrt(fA fB)) [r15]. The
// .rag inertias are raised up the constraint tree (factor 1.5) at load.
class AccessorySim {
public:
    // False when the rig has none of `bones` with a .rag body.
    // `groups`: the profile's ragdoll_collision_group, 8 bone-key lists (none: nothing collides).
    bool init(const bandanim::Rig& rig, const havok::Physics& rag, const std::vector<uint32_t>& bones,
              const std::vector<std::vector<uint32_t>>& groups);
    bool empty() const { return dynamic_ == 0; }
    // True when the bone is an accessory (a simulated body).
    bool isDynamic(int bone) const {
        const int b = bone >= 0 && size_t(bone) < bodyOf_.size() ? bodyOf_[size_t(bone)] : -1;
        return b >= 0 && bodies_[size_t(b)].dynamic;
    }
    // The animated model-space bone matrices at `ms` in `world`, replaced by
    // the simulated ones; `animate(t, world)` gives the animated matrices at
    // a step time. `gravity`: the world's (0, -9.8, 0) in model space.
    // `root`: the object's model-to-world matrix; the bodies live in the
    // world (its rotation and translation, scale dropped) so the object's own
    // turns and moves reach the accessories [research r15 b]; none: model space.
    void apply(double ms, std::vector<bandanim::Mat34>& world, const std::function<void(double, std::vector<bandanim::Mat34>&)>& animate,
               const bandanim::Vec& gravity, const std::vector<double>* resets = nullptr, const bandanim::Mat34* root = nullptr);

    struct Rt {  // a rigid transform: rotation then translation
        bandanim::Quat q;
        bandanim::Vec t;
    };

private:
    struct Body {
        int bone = -1;
        bool dynamic = false;
        float invMass = 0, invInertia = 0;  // keyframed: 0
        bandanim::Vec com;                  // centre of mass in the body frame
        float maxLin = 0, maxAng = 0, linDamp = 0, angDamp = 0;
        float friction = 0, restitution = 0;  // the .rag material
        Rt boneFromBody;                    // bone = body * boneFromBody (the bind poses)
        havok::Shape shape;                 // the .rag collidable (capsule / translated box), body frame
        std::string name;
        int layer = 31;                     // the collision layer (16 + group, 31: none)
    };
    struct Con {
        int a = -1, b = -1;  // child, parent (indices into bodies_)
        enum Kind { Ragdoll, Hinge, Prismatic, Other } kind = Other;
        bool active = false;  // in the world: the child is an accessory body
        Rt fa, fb;            // the constraint frames in the bodies
        havok::Constraint d;
    };
    struct BodyState {
        Rt x;
        bandanim::Vec v, w;  // the centre of mass's velocity, the angular velocity (model space)
    };
    struct State {
        int64_t step = 0;
        std::vector<BodyState> b;
    };
    void targets(const std::vector<bandanim::Mat34>& world, std::vector<Rt>& out) const;
    void step(State& s, const std::vector<bandanim::Mat34>& world, const bandanim::Vec& gravity) const;
    // ragdoll_markforreset: the step's frame is one of the 2 after a reset time.
    static bool resetting(int64_t step, const std::vector<double>* resets);
    void solve(std::vector<BodyState>& s, const Con& c, float h) const;
    // The contacts of the accessory bodies with the shapes their layer
    // meets: non-penetration rows, solved before the joints.
    void contacts(std::vector<BodyState>& s, float h) const;
    float worstOverlap(const std::vector<BodyState>& s, int& who, int& into) const;
    void pose(const State& s, std::vector<bandanim::Mat34>& world) const;

    std::vector<Body> bodies_;
    std::vector<Con> cons_;
    std::vector<int> bodyOf_;  // bone -> body (-1)
    std::vector<int> parent_;
    std::vector<char> collides_;  // bodies_ x bodies_: the pair has contacts
    bool noContacts_ = false;
    bool noBounce_ = false, noFriction_ = false;  // GD06_RAGDOLL_NOBOUNCE / NOFRICTION (development aids)     // GD06_RAGDOLL_NOCONTACTS (development aid: the pre-212 joints only)
    int dynamic_ = 0;
    State cur_;
    bool started_ = false;
    std::deque<State> history_;  // the last steps (a query earlier than the newest step)
    Rt frame_{{0, 0, 0, 1}, {0, 0, 0}};  // model -> the simulation's world (the object's rotation and translation)
    bool framed_ = false;                 // frame_ set by an earlier apply
};
