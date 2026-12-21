// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <memory>
#include <unordered_map>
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
    // Extra performance events read with the song's (the intro transition's
    // ScriptTable Band_PlayClip entries, careerintro: render/venue_stage.cpp),
    // set before start; the structs must outlive the band.
    void setExtraPerformance(std::vector<const qb::Struct*> events) { extraPerf_ = std::move(events); }
    bool attach(gfx::RenderDevice& device, std::string& error);
    // attach a member at a time (the venue's attach steps, one a frame:
    // docs/render.md "Loading without a stutter"): 1 done, 0 more, -1 failed.
    int attachStep(gfx::RenderDevice& device, std::string& error);
    void advance(double ms);
    // The player's note judged at `ms` (a 60 Hz step): the player's band member's missed-note strum.
    void playerNote(double ms, bool hit);
    void draw(double ms, const venue::CamPose& cam, const venue::Venue& v, const std::vector<venue::LightState>& lights,
              const venue::LightShow& show);

    // The world position of `bone` of the member whose object is `member`
    // (Guitarist, Bassist, Drummer, vocalist) at the last advance; false if
    // there is no such member or bone.
    bool bonePos(uint32_t member, uint32_t bone, venue::Vec3& out) const;
    // `<member> : hide` / `: Unhide` (Hide_Band: practicemode_init) [C scripts]: not drawn while hidden.
    bool setHidden(uint32_t member, bool hidden) {
        bool found = false;
        for (Entry& e : members_)
            if (e.model && e.model->member.object == member) e.hidden = hidden, found = true;
        return found;
    }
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
        bandanim::Mat34 root;  // model -> world: the waypoint's position and rotation, the profile's scale (at the last evaluate)
        bandanim::Mat34 home;  // root on its own start waypoint
        std::string rootNode;  // the node `root` is on ("": its own; Animator::startNodeAt)
        const venue::Venue* venue = nullptr;
        float scale = 1.0f;
        bool placed = false;   // its waypoint exists
        bool hidden = false;   // setHidden
        int view = -1;
        std::vector<uint32_t> lightGroups;
        std::vector<bandanim::Mat34> world, skin;  // at the last evaluate
        double evaluatedAt = -1e18;
        std::unique_ptr<AccessorySim> acc;  // the accessory bones' swing (render/band_ragdoll.h)
        bandanim::Vec gravity{0, -9.8f, 0};  // in model space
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
    // The members' poses at `ms` (after evaluate) checked against what a
    // body can do (walk band_motion, chartest): finite, every limb within
    // 15 % / 5 cm of its bind length, the accessory bones on their joints,
    // the hands on their IK targets (within 10 cm) while the chains are on.
    // "" when plausible, else the first problem.
    std::string plausible(double ms) const;
    // A fresh copy of this band played from its start to each of `times`
    // (ascending song ms) at 60 and at 240 fps: "" when every bone of every
    // member is where it is at the other rate (1 mm) and plausible, else
    // the first difference. `checked`: the poses compared.
    std::string frameRateCheck(const std::vector<double>& times, int& checked) const;
    // One member's pose at `ms` (its animation and accessory bones; after its advance).
    static void evaluateEntry(Entry& e, double ms);
    // A member's model -> world on <zone><suffix> (a TRG_Waypoint node) at
    // `scale`; false (the origin) if the zone has no such node.
    static bool nodeRoot(const venue::Venue* v, const std::string& suffix, float scale, bandanim::Mat34& out);
    // Draws the band's opaque meshes with a light's engine constants into
    // the bound (shadow) target; the next draw at the same `ms` reuses the
    // skinning.
    void drawShadow(double ms, const gh3shader::Globals& light, const venue::Venue& v, const std::vector<venue::LightState>& lights,
                    const venue::LightShow& show);

private:
    // startWith's arguments (frameRateCheck's copies).
    const Disc* disc_ = nullptr;
    const Globals* g_ = nullptr;
    const venue::Venue* venue_ = nullptr;
    const Chart* chart_ = nullptr;
    const venue::PerfTimeline* perf_ = nullptr;
    std::vector<band::Member> chosen_;
    double startMs_ = 0;
    size_t attached_ = 0;  // members attachStep uploaded
    std::unordered_map<uint32_t, gfx::TextureId> made_;  // the next member's textures (BandView::prepare)
    std::shared_ptr<band::Library> lib_;  // band::Library::shared
    std::shared_ptr<const Pak> globalPak_;  // the ragdolls' .rag files
    std::shared_ptr<const matlib::Library> shaderLib_;
    double skinnedAt_ = -1e18;  // the shadow pass's song time  // GH3's material library (render/gh3_shader.h)
    std::vector<Entry> members_;
    std::vector<const qb::Struct*> extraPerf_;  // setExtraPerformance
    std::vector<qb::File> songFiles_;  // the song's .qb (its performance array)
    std::unique_ptr<BandView> view_;
};
