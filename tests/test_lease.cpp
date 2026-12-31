// The second panel's lease (platform/DrmLeaseScreen.cpp) against a fake compositor: a libwayland-server
// display on a socket of its own, offering connectors and answering lease requests with the protocol's
// code made from the XML. With ENCORE_TEST_DRM_CARD=/dev/dri/cardN (a virtual card: `modprobe vkms`) it
// hands the game that card as the lease, and the mode set and the drawing run for real.
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wayland-server.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Test.h"
#include "core/File.h"
#include "core/Png.h"
#include "gfx/DotRaster.h"
#include "drm-lease-v1-server-protocol.h"
#include "gfx/DotBoard.h"
#include "platform/SecondScreen.h"

using namespace encore;

namespace {

struct Offer {
  std::string name;
  uint32_t id;
  bool withdrawn = false;
};

/// A compositor that only offers panels to lease.
class FakeCompositor {
 public:
  explicit FakeCompositor(std::vector<Offer> offers) : offers_(std::move(offers)) {
    dir_ = std::filesystem::temp_directory_path() / ("encore-lease-test-" + std::to_string(getpid()) + "-" + std::to_string(++counter_));
    std::filesystem::create_directories(dir_);
    setenv("XDG_RUNTIME_DIR", dir_.c_str(), 1);
    unsetenv("GAMESCOPE_WAYLAND_DISPLAY");
    display_ = wl_display_create();
    socket_ = "fake-lease-" + std::to_string(getpid()) + "-" + std::to_string(counter_);
    wl_display_add_socket(display_, socket_.c_str());
    setenv("WAYLAND_DISPLAY", socket_.c_str(), 1);
    global_ = wl_global_create(display_, &wp_drm_lease_device_v1_interface, 1, this, &FakeCompositor::bindDevice);
    thread_ = std::thread([this] { run(); });
  }
  ~FakeCompositor() {
    stop_ = true;
    thread_.join();
    wl_display_destroy_clients(display_);
    wl_display_destroy(display_);
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

  /// What to hand over as the lease: a descriptor made on the server's thread.
  std::function<int()> makeFd = [] { int p[2]; return pipe(p) == 0 ? (close(p[0]), p[1]) : -1; };
  bool refuse = false;
  /// Accepts connections and then says nothing at all.
  std::atomic<bool> mute{false};
  /// Closes the connection of whoever asks for a lease, instead of answering.
  bool hangUp = false;

  std::vector<uint32_t> requested() { std::lock_guard<std::mutex> g(m_); return requested_; }
  int leases() { std::lock_guard<std::mutex> g(m_); return leases_; }
  void finishLease() { finish_ = true; }

 private:
  struct Connector {
    FakeCompositor* owner;
    Offer offer;
  };
  struct Request {
    FakeCompositor* owner;
    uint32_t connector = 0;
  };

  void run() {
    while (!stop_) {
      if (mute) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        continue;
      }
      wl_event_loop_dispatch(wl_display_get_event_loop(display_), 10);
      wl_display_flush_clients(display_);
      if (finish_.exchange(false) && lease_) wp_drm_lease_v1_send_finished(lease_);
    }
  }

  static void bindDevice(wl_client* client, void* data, uint32_t version, uint32_t id) {
    auto* self = static_cast<FakeCompositor*>(data);
    wl_resource* device = wl_resource_create(client, &wp_drm_lease_device_v1_interface, static_cast<int>(version), id);
    static const struct wp_drm_lease_device_v1_interface impl = {
        [](wl_client* c, wl_resource* r, uint32_t newId) {
          wl_resource* request = wl_resource_create(c, &wp_drm_lease_request_v1_interface, wl_resource_get_version(r), newId);
          auto* state = new Request{static_cast<FakeCompositor*>(wl_resource_get_user_data(r)), 0};
          static const struct wp_drm_lease_request_v1_interface requestImpl = {
              [](wl_client*, wl_resource* req, wl_resource* connector) {
                static_cast<Request*>(wl_resource_get_user_data(req))->connector = static_cast<Connector*>(wl_resource_get_user_data(connector))->offer.id;
              },
              [](wl_client* c2, wl_resource* req, uint32_t leaseId) {
                auto* st = static_cast<Request*>(wl_resource_get_user_data(req));
                FakeCompositor* owner = st->owner;
                {
                  std::lock_guard<std::mutex> g(owner->m_);
                  owner->requested_.push_back(st->connector);
                }
                if (owner->hangUp) {
                  shutdown(wl_client_get_fd(c2), SHUT_RDWR);  // (the connection dropped; the server cleans up on its own)
                  wl_resource_destroy(req);
                  return;
                }
                wl_resource* lease = wl_resource_create(c2, &wp_drm_lease_v1_interface, wl_resource_get_version(req), leaseId);
                static const struct wp_drm_lease_v1_interface leaseImpl = {[](wl_client*, wl_resource* l) { wl_resource_destroy(l); }};
                wl_resource_set_implementation(lease, &leaseImpl, owner, [](wl_resource* l) {
                  auto* o = static_cast<FakeCompositor*>(wl_resource_get_user_data(l));
                  if (o->lease_ == l) o->lease_ = nullptr;
                });
                if (owner->refuse) {
                  wp_drm_lease_v1_send_finished(lease);
                } else {
                  const int fd = owner->makeFd();
                  {
                    std::lock_guard<std::mutex> g(owner->m_);
                    ++owner->leases_;
                  }
                  if (fd >= 0) {
                    owner->lease_ = lease;
                    wp_drm_lease_v1_send_lease_fd(lease, fd);
                    close(fd);
                  }
                }
                wl_resource_destroy(req);
              }};
          wl_resource_set_implementation(request, &requestImpl, state, [](wl_resource* r2) { delete static_cast<Request*>(wl_resource_get_user_data(r2)); });
        },
        [](wl_client*, wl_resource* r) { wl_resource_destroy(r); }};
    wl_resource_set_implementation(device, &impl, self, nullptr);
    const int devnull = open("/dev/null", O_RDWR | O_CLOEXEC);
    wp_drm_lease_device_v1_send_drm_fd(device, devnull);
    close(devnull);
    for (const Offer& offer : self->offers_) {
      wl_resource* connector = wl_resource_create(client, &wp_drm_lease_connector_v1_interface, static_cast<int>(version), 0);
      static const struct wp_drm_lease_connector_v1_interface connectorImpl = {[](wl_client*, wl_resource* c) { wl_resource_destroy(c); }};
      wl_resource_set_implementation(connector, &connectorImpl, new Connector{self, offer},
                                     [](wl_resource* c) { delete static_cast<Connector*>(wl_resource_get_user_data(c)); });
      wp_drm_lease_device_v1_send_connector(device, connector);
      wp_drm_lease_connector_v1_send_name(connector, offer.name.c_str());
      wp_drm_lease_connector_v1_send_description(connector, offer.name.c_str());
      wp_drm_lease_connector_v1_send_connector_id(connector, offer.id);
      wp_drm_lease_connector_v1_send_done(connector);
      if (offer.withdrawn) wp_drm_lease_connector_v1_send_withdrawn(connector);
    }
    wp_drm_lease_device_v1_send_done(device);
  }

  std::vector<Offer> offers_;
  std::filesystem::path dir_;
  std::string socket_;
  wl_display* display_ = nullptr;
  wl_global* global_ = nullptr;
  std::thread thread_;
  std::atomic<bool> stop_{false}, finish_{false};
  std::mutex m_;
  std::vector<uint32_t> requested_;
  int leases_ = 0;
  wl_resource* lease_ = nullptr;
  static inline int counter_ = 0;
};

void clearEnv() {
  unsetenv("ENCORE_SECOND_SCREEN_CONNECTOR");
  unsetenv("ENCORE_SECOND_SCREEN_ROTATION");
  unsetenv("ENCORE_SECOND_SCREEN_DUMP");
}

}  // namespace

TEST(a_compositor_with_nothing_to_lease_gives_no_panel) {
  clearEnv();
  FakeCompositor compositor({});
  CHECK(openLeasedDotScreen() == nullptr);
  CHECK(compositor.requested().empty());
}

TEST(the_first_connector_offered_is_asked_for_unless_one_is_named) {
  clearEnv();
  FakeCompositor compositor({{"DSI-1", 31}, {"HDMI-A-1", 47}});
  CHECK(openLeasedDotScreen() == nullptr);  // (the descriptor handed over is a pipe, not a panel)
  CHECK(compositor.requested() == std::vector<uint32_t>{31});
  setenv("ENCORE_SECOND_SCREEN_CONNECTOR", "HDMI-A-1", 1);
  CHECK(openLeasedDotScreen() == nullptr);
  CHECK(compositor.requested() == (std::vector<uint32_t>{31, 47}));
  CHECK_EQ(compositor.leases(), 2);
  setenv("ENCORE_SECOND_SCREEN_CONNECTOR", "VGA-1", 1);  // (not offered: nothing is asked)
  CHECK(openLeasedDotScreen() == nullptr);
  CHECK_EQ(compositor.requested().size(), std::size_t{2});
  clearEnv();
}

TEST(a_withdrawn_connector_is_not_asked_for) {
  clearEnv();
  FakeCompositor compositor({{"DSI-1", 31, true}, {"DSI-2", 32}});
  CHECK(openLeasedDotScreen() == nullptr);
  CHECK(compositor.requested() == std::vector<uint32_t>{32});
}

TEST(a_refused_lease_gives_no_panel) {
  clearEnv();
  FakeCompositor compositor({{"DSI-1", 31}});
  compositor.refuse = true;
  CHECK(openLeasedDotScreen() == nullptr);
  CHECK_EQ(compositor.requested().size(), std::size_t{1});
  CHECK_EQ(compositor.leases(), 0);
}

TEST(without_a_compositor_there_is_nothing_to_say) {
  clearEnv();
  setenv("XDG_RUNTIME_DIR", "/nonexistent", 1);
  setenv("WAYLAND_DISPLAY", "no-such-socket", 1);
  unsetenv("GAMESCOPE_WAYLAND_DISPLAY");
  CHECK(openLeasedDotScreen() == nullptr);
}

// A compositor that takes the connection and never answers must not hold the game's start-up.
TEST(a_compositor_that_says_nothing_does_not_hold_the_game) {
  clearEnv();
  FakeCompositor compositor({{"DSI-1", 31}});
  compositor.mute = true;
  std::atomic<bool> done{false};
  std::thread asker([&] {
    CHECK(openLeasedDotScreen() == nullptr);
    done = true;
  });
  for (int i = 0; i < 200 && !done; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  const bool returned = done;
  compositor.mute = false;  // (let a stuck asker go, so the test ends either way)
  asker.join();
  CHECK(returned);
  CHECK(compositor.requested().empty());
}

// A compositor that drops the connection when the lease is asked for gives no panel, and no crash.
TEST(a_compositor_that_hangs_up_on_the_request_gives_no_panel) {
  clearEnv();
  FakeCompositor compositor({{"DSI-1", 31}});
  compositor.hangUp = true;
  CHECK(openLeasedDotScreen() == nullptr);
  CHECK_EQ(compositor.leases(), 0);
}

// With a virtual card (ENCORE_TEST_DRM_CARD): the whole of it, the mode set and the picture included.
TEST(a_leased_virtual_card_is_set_up_drawn_on_and_given_back) {
  const char* card = std::getenv("ENCORE_TEST_DRM_CARD");
  if (!card || !*card) {
    std::printf("  (skipped: ENCORE_TEST_DRM_CARD is not set)\n");
    return;
  }
  clearEnv();
  const std::filesystem::path dir = std::getenv("ENCORE_TEST_DUMP_DIR") ? std::filesystem::path(std::getenv("ENCORE_TEST_DUMP_DIR")) : std::filesystem::temp_directory_path();
  std::filesystem::create_directories(dir);
  // (the connector's number as the card has it, from sysfs: card2-Virtual-1 is card2's connector)
  uint32_t connectorId = 0;
  if (const char* env = std::getenv("ENCORE_TEST_DRM_CONNECTOR")) connectorId = static_cast<uint32_t>(std::atoi(env));
  CHECK(connectorId != 0);
  FakeCompositor compositor({{"Virtual-1", connectorId}});
  const std::string cardPath = card;
  compositor.makeFd = [cardPath] { return open(cardPath.c_str(), O_RDWR | O_CLOEXEC); };

  const Rgb on{255, 160, 0}, off{14, 14, 14};
  std::vector<Rgb> dots(DotBoard::kDisplayWide * DotBoard::kDisplayHigh, off);
  for (int x = 4; x < 60; ++x) dots[static_cast<std::size_t>(3 * DotBoard::kDisplayWide + x)] = on;
  const DotBoard display = flatBoard(dots, off);
  BoardGame game;
  game.players = 2;
  game.player = 1;
  game.ball = 2;
  game.scores[0] = Bcd::of("1234567");
  game.scores[1] = Bcd::of("89000");
  const DotBoard numbers = numbersBoardWide(game, on, off);

  for (const char* degrees : {"0", "90", "180", "270"}) {
    const std::filesystem::path png = dir / (std::string("lease-panel-") + degrees + ".png");
    std::filesystem::remove(png);
    setenv("ENCORE_SECOND_SCREEN_ROTATION", degrees, 1);
    setenv("ENCORE_SECOND_SCREEN_DUMP", png.c_str(), 1);
    auto screen = openLeasedDotScreen();
    CHECK(screen != nullptr);
    if (!screen) continue;
    CHECK(screen->alive());
    screen->show(display, numbers);
    CHECK(std::filesystem::exists(png));
    if (std::string(degrees) == "0") {
      // the system takes the panel back: the screen says so, and is to be closed
      compositor.finishLease();
      bool alive = true;
      for (int i = 0; i < 100 && alive; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        alive = screen->alive();
      }
      CHECK(!alive);
    }
  }
  clearEnv();
}

// The picture a Thor's bottom panel (1240 by 1080 in its own pixels, mounted turned) gets, for looking at:
// with ENCORE_TEST_DUMP_DIR set, one PNG for each way the panel can be mounted.
TEST(the_panel_picture_is_kept_for_looking_at) {
  const char* dumpDir = std::getenv("ENCORE_TEST_DUMP_DIR");
  if (!dumpDir || !*dumpDir) {
    std::printf("  (skipped: ENCORE_TEST_DUMP_DIR is not set)\n");
    return;
  }
  std::filesystem::create_directories(dumpDir);
  const Rgb on{255, 160, 0}, off{14, 14, 14};
  std::vector<Rgb> dots(DotBoard::kDisplayWide * DotBoard::kDisplayHigh, off);
  for (int y = 2; y < 14; ++y)
    for (int x = 4; x < 60; ++x)
      if ((x / 4 + y / 3) % 2 == 0 || y == 2 || x == 4) dots[static_cast<std::size_t>(y * DotBoard::kDisplayWide + x)] = on;
  BoardGame game;
  game.players = 2;
  game.player = 1;
  game.ball = 2;
  game.scores[0] = Bcd::of("1234567");
  game.scores[1] = Bcd::of("89000");
  const DotBoard display = flatBoard(dots, off);
  const DotBoard numbers = numbersBoardWide(game, on, off);
  for (const int degrees : {0, 90, 180, 270}) {
    const Turn turn = turnFromDegrees(degrees);
    const int w = 1240, h = 1080;
    std::vector<u32> pixels(static_cast<std::size_t>(w) * h, 0xFF00FF);
    drawBoardsInto(pixels.data(), static_cast<std::size_t>(w), w, h, turn, display, numbers);
    std::vector<u8> rgb(pixels.size() * 3);
    for (std::size_t i = 0; i < pixels.size(); ++i)
      rgb[i * 3] = static_cast<u8>(pixels[i] >> 16), rgb[i * 3 + 1] = static_cast<u8>(pixels[i] >> 8), rgb[i * 3 + 2] = static_cast<u8>(pixels[i]);
    CHECK(writeRgbPng(std::filesystem::path(dumpDir) / ("thor-panel-" + std::to_string(degrees) + ".png"), rgb.data(), w, h));
  }
}
