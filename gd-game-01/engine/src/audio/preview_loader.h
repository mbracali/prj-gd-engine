// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// W12F-11 (#173, #189): a custom song's hover preview is prepared off the UI
// thread. Reading a foreign song's audio from its disc (a Rock Band mogg is
// AES-decrypted whole), decoding its preview window and transcoding it to VGS
// took hundreds of ms on the UI thread at every row, so the list stalled. One
// job runs at a time on its own thread; a newer request replaces the waiting
// one (the cursor moved on), and the UI thread takes the result in poll().
// (gd02 and gd04 have the same helper.)
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>

template <class Result>
class PreviewLoader {
public:
    // The job runs on the worker thread; `cancel` turns true when its result is
    // no longer wanted (a long job may stop early, the result is dropped).
    using Job = std::function<Result(const std::atomic<bool>& cancel)>;

    PreviewLoader() = default;
    PreviewLoader(const PreviewLoader&) = delete;
    PreviewLoader& operator=(const PreviewLoader&) = delete;
    ~PreviewLoader() { cancel(); }

    // Asks for `key`'s result; replaces a request still waiting. A job already
    // running for another key is asked to stop (for this key, it goes on).
    void request(std::string key, Job job) {
        if (run_ && !run_->cancel && runKey_ == key) {  // already being prepared
            pending_ = nullptr;
            pendingKey_.clear();
            return;
        }
        pendingKey_ = std::move(key);
        pending_ = std::move(job);
        if (run_ && runKey_ != pendingKey_) run_->cancel = true;
        start();
    }
    // Drops the waiting request and asks the running job to stop (no wait).
    void drop() {
        pending_ = nullptr;
        pendingKey_.clear();
        if (run_) run_->cancel = true;
    }
    // Stops and waits for the worker (before the data it reads goes away, or
    // before the UI thread reads the same discs itself).
    void cancel() {
        drop();
        if (run_) {
            if (run_->thread.joinable()) run_->thread.join();
            run_.reset();
        }
    }
    // UI thread, once a frame: true with the finished job's key and result
    // (never a cancelled one's); then starts the waiting request, if any.
    bool poll(std::string& key, Result& out) {
        bool got = false;
        if (run_ && run_->done) {
            run_->thread.join();
            if (!run_->cancel) key = runKey_, out = std::move(run_->result), got = true;
            run_.reset();
        }
        start();
        return got;
    }
    bool busy() const { return run_ != nullptr || pending_ != nullptr; }

private:
    struct Run {
        std::atomic<bool> cancel{false}, done{false};
        Result result{};
        std::thread thread;
    };
    void start() {
        if (run_ || !pending_) return;
        run_ = std::make_unique<Run>();
        runKey_ = std::move(pendingKey_);
        pendingKey_.clear();
        Run* r = run_.get();
        r->thread = std::thread([r, job = std::move(pending_)] {
            try {
                r->result = job(r->cancel);
            } catch (...) {
                r->cancel = true;  // no result
            }
            r->done = true;
        });
        pending_ = nullptr;
    }

    std::unique_ptr<Run> run_;
    std::string runKey_, pendingKey_;
    Job pending_;
};
