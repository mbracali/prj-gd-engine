// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "data/band.h"
#include "data/qb.h"
#include "render/band_anim.h"
#include "render/band_ragdoll.h"
#include "data/pak.h"
#include "render/band_view.h"
#include "render/venue_camera.h"

class Disc;
class Globals;
struct Chart;
namespace gfx {
class RenderDevice;
}

// A song's band on the venue's stage (docs/band.md): create_band's members,
// each at its start waypoint (<zone>_TRG_Waypoint_<member>_Start,
// get_start_node_id), animated by the song clock (render/band_anim.h) and
// drawn with the venue's band lights (render/band_view.h). The cameras ask
// it where a member's bone is (lookat / lookatbone).
class Band {
public:
    // Chooses and loads the members (not uploaded until attach). `perf`: the
    // crowd performance timeline the animations read (may be null). False
    // and `error` when a member cannot be loaded.
    bool start(const Disc& disc, const Globals& g, const venue::Venue& v, const Chart& chart, uint32_t songKey,
               const venue::PerfTimeline* perf, double startMs, std::string& error);
    // Loads the given members instead of create_band's (--chartest).
    bool startWith(const Disc& disc, const Globals& g, const venue::Venue* v, const Chart& chart, const std::vector<band::Member>& members,
                   const venue::PerfTimeline* perf, double startMs, std::string& error);
    bool attach(gfx::RenderDevice& device, std::string& error);
    void advance(double ms);
    // gem_scroller's gem_offset (ms) for every member's iterators (notes Round 23).
    void setGemOffset(double ms) {
        for (Entry& e : members_) e.anim.setGemOffset(ms);
    }
    // The player's note judged at `ms` (a 60 Hz step): the player's band member's missed-note strum.
    void playerNote(double ms, bool hit);
    void draw(double ms, const venue::CamPose& cam, const venue::Venue& v, const std::vector<venue::LightState>& lights,
              const venue::LightShow& show);

    // The world position of `bone` of the member whose object is `member`
    // (Guitarist, Bassist, Drummer, vocalist) at the last advance; false if
    // there is no such member or bone.
    bool bonePos(uint32_t member, uint32_t bone, venue::Vec3& out) const;
    // The same at song time `ms` without changing the band's evaluated state
    // (the last evaluate's when it was at `ms`; else the member's animation
    // alone, no accessory physics): the camera drift's earlier frames.
    bool bonePosAt(uint32_t member, uint32_t bone, double ms, venue::Vec3& out) const;
    // `<member> : hide` / `: Unhide` (Hide_Band: practicemode_init) [C scripts]: not drawn while hidden.
    bool setHidden(uint32_t member, bool hidden) {
        bool found = false;
        for (Entry& e : members_)
            if (e.model && e.model->member.object == member) e.hidden = hidden, found = true;
        return found;
    }
    // `<member> : switchoffatomic / switchonatomic {$musician_extra_instrument}`
    // (hide_extra_instrument, unhide_instrument, ...: Sweet Emotion's
    // super_airbag_hide, Shakin' My Cage's guitars) [C scripts]: the part
    // not drawn while off. False if there is no such member.
    bool setAtomicHidden(uint32_t member, band::Atomic part, bool hidden);
    // play_special_anim on the member of `role` (play_win_anims / play_lose_anims).
    void playSpecial(band::Role role, uint32_t stance, uint32_t anim, double ms, float blend = 0.2f, int disableArms = 2) {
        for (Entry& e : members_)
            if (e.anim.role() == role) e.anim.playSpecial(stance, anim, ms, blend, disableArms);
    }
    // play_outro: every member's song events stop at `ms`.
    void endSongEvents(double ms) {
        for (Entry& e : members_) e.anim.endSongEvents(ms);
    }
    // Band_ChangeStance on the member of `role` (play_intro_anims).
    void changeStance(band::Role role, uint32_t stance, bool noWait, double ms) {
        for (Entry& e : members_)
            if (e.anim.role() == role) e.anim.changeStance(stance, noWait, ms);
    }
    // The member whose object is `member` (Guitarist, Bassist, Drummer, vocalist); null: none.
    bandanim::Animator* animatorOf(uint32_t member) {
        for (Entry& e : members_)
            if (e.model && e.model->member.object == member) return &e.anim;
        return nullptr;
    }
    void playClip(band::Role role, uint32_t clip, uint32_t stance, bool cycle, double ms) {
        for (Entry& e : members_)
            if (e.anim.role() == role) e.anim.playClip(clip, stance, cycle, ms);
    }
    // The members' due ped_animevents (Animator::clipEvents), taken.
    std::vector<bandanim::Animator::ClipEvent> takeClipEvents() {
        std::vector<bandanim::Animator::ClipEvent> out;
        for (Entry& e : members_) {
            auto& q = e.anim.clipEvents();
            out.insert(out.end(), q.begin(), q.end());
            q.clear();
        }
        return out;
    }

    struct Entry {
        std::unique_ptr<band::Model> model;
        bandanim::Animator anim;
        bandanim::Mat34 root;  // model -> world: the waypoint's position and rotation, the profile's scale
        bool placed = false;   // its waypoint exists
        // Band_MoveToNode / Band_MoveToStartNode: from each time (song ms) on
        // the member stands at that waypoint, facing its direction (#209).
        std::vector<std::pair<double, bandanim::Mat34>> moves;
        size_t moveAt = 0;
        double headingLogAt = -1e18;  // GD06_HEADINGLOG
        double firstEvalMs = -1e18;   // GD06_BAND_FREEZE
        bool hidden = false;   // setHidden
        int view = -1;
        std::vector<uint32_t> lightGroups;
        std::vector<bandanim::Mat34> world, skin;  // at the last evaluate
        double evaluatedAt = -1e18;
        std::unique_ptr<AccessorySim> acc;  // the accessory bones' swing (render/band_ragdoll.h)
        bandanim::Vec gravity{0, -9.8f, 0};  // in model space
        uint32_t loggedClip = ~0u, loggedStance = ~0u;  // GD06_BANDCLIPLOG
        uint8_t hiddenAtomics = 0;  // switchoffatomic's parts (bit 1 << band::Atomic)
    };
    const std::vector<Entry>& members() const { return members_; }
    std::vector<Entry>& members() { return members_; }
    const BandView* view() const { return view_.get(); }
    BandView* view() { return view_.get(); }
    // A member's accessory-bone ragdoll (null: none), as the band's members
    // get it (shared with the menus' characters, ui/menu_objects.h);
    // `globalPak`: ZONES/global.pak, loaded on first use.
    static std::unique_ptr<AccessorySim> accessorySim(const Disc& disc, const Globals& g, const band::Member& m, const bandanim::Rig& rig,
                                                      std::shared_ptr<const Pak>& globalPak);
    // The skeletons and perm_anims clips (shared with the crowd, render/crowd.h).
    const band::Library& library() const { return *lib_; }
    // The song pak's .qb files (its <song>_performance array).
    const std::vector<qb::File>& songFiles() const { return songFiles_; }
    // Evaluates every member's pose at `ms` (after advance).
    void evaluate(double ms);
    // One member's pose at `ms` (its animation and accessory bones; after its advance).
    static void evaluateEntry(Entry& e, double ms);
    // Draws the band's opaque meshes with a light's engine constants into
    // the bound (shadow) target; the next draw at the same `ms` reuses the
    // skinning.
    // `doubleSided`: the constants for the cull-none materials (null: `light`).
    void drawShadow(double ms, const gh3shader::Globals& light, const venue::Venue& v, const std::vector<venue::LightState>& lights,
                    const venue::LightShow& show, const gh3shader::Globals* doubleSided = nullptr);

private:
    std::shared_ptr<band::Library> lib_;  // band::Library::shared
    std::shared_ptr<const Pak> globalPak_;  // the ragdolls' .rag files
    std::shared_ptr<const matlib::Library> shaderLib_;
    double skinnedAt_ = -1e18;  // the shadow pass's song time  // GH3's material library (render/gh3_shader.h)
    std::vector<Entry> members_;
    std::vector<qb::File> songFiles_;  // the song's .qb (its performance array)
    std::unique_ptr<BandView> view_;
};
