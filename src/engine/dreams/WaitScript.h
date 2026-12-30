#pragma once
// A game's flow as PD.EXE has it: a run of steps, each waiting some frames, or running until it says it is done. What a
// step adds while it runs goes in front of what was already waiting, so that one step can be a whole run of them.
#include <deque>
#include <functional>
#include <iterator>
#include <vector>

namespace encore {

class WaitScript {
 public:
  /// Runs `run` once, `frames` frames from when it comes to the front.
  void after(int frames, std::function<void()> run) {
    if (log_) log_->push_back(frames);
    add(Step{frames, [run = std::move(run)] {
               run();
               return true;
             }});
  }
  /// Runs `run` every frame once it is at the front, until it gives true.
  void until(std::function<bool()> run) {
    if (log_) log_->push_back(-1);
    add(Step{0, std::move(run)});
  }
  /// One frame: as many steps as are due.
  void frame() {
    while (!steps_.empty()) {
      if (steps_.front().wait > 0) {
        --steps_.front().wait;
        return;
      }
      // (taken out first: a step may clear the script, as ending the game does)
      Step step = std::move(steps_.front());
      steps_.pop_front();
      std::vector<Step> added;
      nested_ = &added;
      const bool done = step.run();
      nested_ = nullptr;
      if (!done) {
        steps_.push_front(std::move(step));
        return;
      }
      steps_.insert(steps_.begin(), std::make_move_iterator(added.begin()), std::make_move_iterator(added.end()));
    }
  }
  void clear() { steps_.clear(); }
  bool empty() const { return steps_.empty(); }
  /// Each wait asked for is put here (a number of frames, or -1 for a step that runs until it is done): for the referee.
  void logTo(std::vector<int>* waits) { log_ = waits; }

 private:
  struct Step {
    int wait = 0;               ///< PD frames before it runs
    std::function<bool()> run;  ///< true when done; false to be run again next frame
  };
  void add(Step step) {
    if (nested_) nested_->push_back(std::move(step));
    else steps_.push_back(std::move(step));
  }
  std::deque<Step> steps_;
  std::vector<Step>* nested_ = nullptr;
  std::vector<int>* log_ = nullptr;
};

}  // namespace encore
