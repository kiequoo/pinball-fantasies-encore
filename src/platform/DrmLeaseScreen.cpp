// A second panel handed over by the system, for the AYN Thor's Game Mode: there the game's window
// is on the top panel in gamescope, which holds the display hardware and offers the bottom
// panel to a client through the drm-lease protocol. The lease gives a file descriptor for that
// panel alone; the dots are drawn on the CPU into a buffer of its own and put on it with one
// atomic mode set (the boards are small and change slowly, so neither OpenGL nor Vulkan is needed).
// Written after zakuro's lease (fearkov/zakuro #36) and the kernel's DRM documentation; not yet
// seen on a Thor.
#include "platform/SecondScreen.h"

#ifdef ENCORE_DRM_LEASE

// Only the headers are needed to build this: libwayland-client and libdrm are opened when it is
// used, so a machine without them (or with a different version) runs the game as before, and
// the package carries neither (a bundled libwayland-client could be older than the system's
// Mesa expects).
#include <dlfcn.h>
#include <drm_fourcc.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client-core.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/Log.h"
#include "core/Png.h"
#include "gfx/DotRaster.h"

namespace encore {

namespace {

// --- the two libraries, opened -----------------------------------------------------------------

#define ENCORE_WAYLAND_FUNCTIONS(X)                                                                                              \
  X(wl_display_connect) X(wl_display_disconnect) X(wl_display_flush) X(wl_display_get_fd) X(wl_display_prepare_read)           \
  X(wl_display_cancel_read) X(wl_display_read_events) X(wl_display_dispatch_pending)                                       \
  X(wl_proxy_marshal_array_flags) X(wl_proxy_add_listener) X(wl_proxy_get_version) X(wl_proxy_destroy)

#define ENCORE_DRM_FUNCTIONS(X)                                                                                                  \
  X(drmSetClientCap) X(drmIoctl) X(drmModeGetConnector) X(drmModeFreeConnector) X(drmModeGetResources) X(drmModeFreeResources)  \
  X(drmModeGetEncoder) X(drmModeFreeEncoder) X(drmModeGetPlaneResources) X(drmModeFreePlaneResources) X(drmModeGetPlane)       \
  X(drmModeFreePlane) X(drmModeObjectGetProperties) X(drmModeFreeObjectProperties) X(drmModeGetProperty) X(drmModeFreeProperty) \
  X(drmModeAddFB2) X(drmModeRmFB) X(drmModeCreatePropertyBlob) X(drmModeDestroyPropertyBlob) X(drmModeAtomicAlloc)            \
  X(drmModeAtomicAddProperty) X(drmModeAtomicCommit) X(drmModeAtomicFree)

struct Api {
#define X(name) decltype(&::name) name = nullptr;
  ENCORE_WAYLAND_FUNCTIONS(X)
  ENCORE_DRM_FUNCTIONS(X)
#undef X
  const wl_interface *registryInterface = nullptr, *callbackInterface = nullptr;
  bool loaded = false, tried = false;
};
Api api;

bool loadApi() {
  if (api.tried) return api.loaded;
  api.tried = true;
  void* wayland = dlopen("libwayland-client.so.0", RTLD_NOW | RTLD_LOCAL);
  void* drm = dlopen("libdrm.so.2", RTLD_NOW | RTLD_LOCAL);
  if (!wayland || !drm) return false;
  bool all = true;
#define X(name) (api.name = reinterpret_cast<decltype(api.name)>(dlsym(wayland, #name))) || (all = false);
  ENCORE_WAYLAND_FUNCTIONS(X)
#undef X
#define X(name) (api.name = reinterpret_cast<decltype(api.name)>(dlsym(drm, #name))) || (all = false);
  ENCORE_DRM_FUNCTIONS(X)
#undef X
  api.registryInterface = static_cast<const wl_interface*>(dlsym(wayland, "wl_registry_interface"));
  api.callbackInterface = static_cast<const wl_interface*>(dlsym(wayland, "wl_callback_interface"));
  api.loaded = all && api.registryInterface && api.callbackInterface;
  return api.loaded;
}

// --- the drm-lease protocol (wp_drm_lease_v1, staging), by hand from its XML --------------------

extern const wl_interface leaseDeviceInterface, leaseConnectorInterface, leaseRequestInterface, leaseInterface;

const wl_interface* kTypes[] = {nullptr, &leaseRequestInterface, &leaseConnectorInterface, &leaseConnectorInterface, &leaseInterface};
const wl_message kDeviceRequests[] = {{"create_lease_request", "n", kTypes + 1}, {"release", "", kTypes}};
const wl_message kDeviceEvents[] = {{"drm_fd", "h", kTypes}, {"connector", "n", kTypes + 2}, {"done", "", kTypes}, {"released", "", kTypes}};
const wl_message kConnectorRequests[] = {{"destroy", "", kTypes}};
const wl_message kConnectorEvents[] = {{"name", "s", kTypes}, {"description", "s", kTypes}, {"connector_id", "u", kTypes}, {"done", "", kTypes}, {"withdrawn", "", kTypes}};
const wl_message kRequestRequests[] = {{"request_connector", "o", kTypes + 3}, {"submit", "n", kTypes + 4}};
const wl_message kLeaseRequests[] = {{"destroy", "", kTypes}};
const wl_message kLeaseEvents[] = {{"lease_fd", "h", kTypes}, {"finished", "", kTypes}};
extern const wl_interface leaseDeviceInterface = {"wp_drm_lease_device_v1", 1, 2, kDeviceRequests, 4, kDeviceEvents};
extern const wl_interface leaseConnectorInterface = {"wp_drm_lease_connector_v1", 1, 1, kConnectorRequests, 5, kConnectorEvents};
extern const wl_interface leaseRequestInterface = {"wp_drm_lease_request_v1", 1, 2, kRequestRequests, 0, nullptr};
extern const wl_interface leaseInterface = {"wp_drm_lease_v1", 1, 1, kLeaseRequests, 2, kLeaseEvents};

wl_proxy* marshal(void* proxy, u32 opcode, const wl_interface* interface, u32 flags, wl_argument* args) {
  auto* p = static_cast<wl_proxy*>(proxy);
  return api.wl_proxy_marshal_array_flags(p, opcode, interface, api.wl_proxy_get_version(p), flags, args);
}

using Listener = void (*)();
template <std::size_t N>
void listen(void* proxy, void (*const (&events)[N])(), void* data) {
  api.wl_proxy_add_listener(static_cast<wl_proxy*>(proxy), const_cast<void (**)()>(events), data);
}

struct Offer {
  void* proxy = nullptr;
  std::string name;
  u32 id = 0;
  bool done = false, withdrawn = false;
};

struct Device {
  void* proxy = nullptr;
  bool done = false;
  std::vector<Offer*> offers;
};

/// The Wayland side: what the compositor offers, and the lease asked of it.
struct Wayland {
  wl_display* display = nullptr;
  void* registry = nullptr;
  std::vector<Device*> devices;
  void* lease = nullptr;
  int leaseFd = -1;
  bool finished = false, synced = false;

  ~Wayland() {
    if (leaseFd >= 0) close(leaseFd);
    if (lease) marshal(lease, 0, nullptr, WL_MARSHAL_FLAG_DESTROY, nullptr);
    for (Device* d : devices) {
      for (Offer* o : d->offers) {
        if (o->proxy) marshal(o->proxy, 0, nullptr, WL_MARSHAL_FLAG_DESTROY, nullptr);
        delete o;
      }
      if (d->proxy) marshal(d->proxy, 1, nullptr, WL_MARSHAL_FLAG_DESTROY, nullptr);
      delete d;
    }
    if (registry) api.wl_proxy_destroy(static_cast<wl_proxy*>(registry));  // (the registry has no destroy request of its own)
    if (display) {
      api.wl_display_flush(display);
      api.wl_display_disconnect(display);
    }
  }

  /// Waits up to `ms` for the compositor to say something, and takes in what it says.
  bool pump(int ms) {
    if (api.wl_display_prepare_read(display) != 0) return api.wl_display_dispatch_pending(display) >= 0;
    if (api.wl_display_flush(display) < 0 && errno != EAGAIN) {
      api.wl_display_cancel_read(display);
      return false;
    }
    pollfd p{api.wl_display_get_fd(display), POLLIN, 0};
    const int r = poll(&p, 1, ms);
    if (r > 0)
      api.wl_display_read_events(display);
    else
      api.wl_display_cancel_read(display);
    return r >= 0 && api.wl_display_dispatch_pending(display) >= 0;
  }

  /// A roundtrip that gives up: false if the compositor has not answered in `ms` (or has gone away).
  bool sync(int ms);
};

// --- the protocol's events ---------------------------------------------------------------------

// (each listener is the events' functions in the protocol's order, called with the object they came
// from after the data pointer given with them)
void connectorName(void* data, void*, const char* name) { static_cast<Offer*>(data)->name = name; }
void connectorDescription(void*, void*, const char*) {}
void connectorId(void* data, void*, u32 id) { static_cast<Offer*>(data)->id = id; }
void connectorDone(void* data, void*) { static_cast<Offer*>(data)->done = true; }
void connectorWithdrawn(void* data, void*) { static_cast<Offer*>(data)->withdrawn = true; }
void (*const kConnector[])() = {reinterpret_cast<Listener>(connectorName), reinterpret_cast<Listener>(connectorDescription),
                                reinterpret_cast<Listener>(connectorId), reinterpret_cast<Listener>(connectorDone),
                                reinterpret_cast<Listener>(connectorWithdrawn)};

void deviceFd(void*, void*, int fd) { close(fd); }  // (the device's own, not the lease)
void deviceConnector(void* data, void*, void* connector) {
  auto* device = static_cast<Device*>(data);
  auto* offer = new Offer;
  offer->proxy = connector;
  device->offers.push_back(offer);
  listen(connector, kConnector, offer);
}
void deviceDone(void* data, void*) { static_cast<Device*>(data)->done = true; }
void deviceReleased(void*, void*) {}
void (*const kDevice[])() = {reinterpret_cast<Listener>(deviceFd), reinterpret_cast<Listener>(deviceConnector),
                             reinterpret_cast<Listener>(deviceDone), reinterpret_cast<Listener>(deviceReleased)};

void leaseFdEvent(void* data, void*, int fd) { static_cast<Wayland*>(data)->leaseFd = fd; }
void leaseFinished(void* data, void*) { static_cast<Wayland*>(data)->finished = true; }
void (*const kLease[])() = {reinterpret_cast<Listener>(leaseFdEvent), reinterpret_cast<Listener>(leaseFinished)};

void callbackDone(void* data, void*, u32) { static_cast<Wayland*>(data)->synced = true; }
void (*const kCallback[])() = {reinterpret_cast<Listener>(callbackDone)};

bool Wayland::sync(int ms) {
  synced = false;
  wl_argument args[1] = {};
  args[0].o = nullptr;
  wl_proxy* callback = marshal(display, 0, api.callbackInterface, 0, args);  // (wl_display.sync)
  if (!callback) return false;
  listen(callback, kCallback, this);
  for (int waited = 0; !synced && waited < ms; waited += 50)
    if (!pump(50)) break;
  api.wl_proxy_destroy(callback);
  return synced;
}

void registryGlobal(void* data, void* registry, u32 name, const char* interface, u32 version) {
  auto* wl = static_cast<Wayland*>(data);
  if (std::strcmp(interface, leaseDeviceInterface.name) != 0 || wl->devices.size() >= 4) return;
  auto* device = new Device;
  const u32 use = std::min<u32>(version, 1);
  // (every argument array is zeroed whole: a union of 8 bytes of which `.n = 0` would set 4, and libwayland reads
  // the new object's slot as a pointer)
  wl_argument args[4] = {};
  args[0].u = name;
  args[1].s = leaseDeviceInterface.name;
  args[2].u = use;
  args[3].o = nullptr;  // (the new object: made by libwayland)
  device->proxy = api.wl_proxy_marshal_array_flags(static_cast<wl_proxy*>(registry), 0, &leaseDeviceInterface, use, 0, args);
  listen(device->proxy, kDevice, device);
  wl->devices.push_back(device);
}
void registryRemove(void*, void*, u32) {}
void (*const kRegistry[])() = {reinterpret_cast<Listener>(registryGlobal), reinterpret_cast<Listener>(registryRemove)};

// --- the panel ---------------------------------------------------------------------------------

u32 propertyId(int fd, u32 object, u32 type, const char* name) {
  u32 found = 0;
  if (drmModeObjectProperties* props = api.drmModeObjectGetProperties(fd, object, type)) {
    for (u32 i = 0; i < props->count_props && !found; ++i)
      if (drmModePropertyRes* p = api.drmModeGetProperty(fd, props->props[i])) {
        if (std::strcmp(p->name, name) == 0) found = p->prop_id;
        api.drmModeFreeProperty(p);
      }
    api.drmModeFreeObjectProperties(props);
  }
  return found;
}

/// The value of a property as its name, if it is one of an enumeration ("panel orientation").
std::string enumValue(int fd, u32 object, u32 type, const char* name) {
  std::string out;
  if (drmModeObjectProperties* props = api.drmModeObjectGetProperties(fd, object, type)) {
    for (u32 i = 0; i < props->count_props; ++i)
      if (drmModePropertyRes* p = api.drmModeGetProperty(fd, props->props[i])) {
        if (std::strcmp(p->name, name) == 0)
          for (int e = 0; e < p->count_enums; ++e)
            if (p->enums[e].value == props->prop_values[i]) out = p->enums[e].name;
        api.drmModeFreeProperty(p);
      }
    api.drmModeFreeObjectProperties(props);
  }
  return out;
}

bool same(const std::vector<Rgb>& a, const std::vector<Rgb>& b) {
  return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(Rgb)) == 0);
}

class LeasedScreen final : public DotScreen {
 public:
  explicit LeasedScreen(std::unique_ptr<Wayland> wl) : wl_(std::move(wl)) {}
  ~LeasedScreen() override {
    if (map_) munmap(map_, size_);
    if (fb_) api.drmModeRmFB(wl_->leaseFd, fb_);
    if (handle_) {
      drm_mode_destroy_dumb destroy{};
      destroy.handle = handle_;
      api.drmIoctl(wl_->leaseFd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
    }
    if (blob_) api.drmModeDestroyPropertyBlob(wl_->leaseFd, blob_);
    // (the lease is given back, and the system has the panel again, when `wl_` closes it)
  }

  /// Sets the panel up on the leased connector: false, with the reason in the log, if it cannot be.
  bool start(u32 connectorId) {
    const int fd = wl_->leaseFd;
    if (api.drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) != 0 || api.drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0) {
      log::error("the leased panel: no atomic mode setting");
      return false;
    }
    drmModeConnector* connector = api.drmModeGetConnector(fd, connectorId);
    if (!connector || connector->count_modes <= 0) {
      log::error("the leased panel has no screen mode");
      if (connector) api.drmModeFreeConnector(connector);
      return false;
    }
    mode_ = connector->modes[0];
    for (int i = 0; i < connector->count_modes; ++i)
      if (connector->modes[i].type & DRM_MODE_TYPE_PREFERRED) {
        mode_ = connector->modes[i];
        break;
      }
    api.drmModeFreeConnector(connector);
    width_ = mode_.hdisplay;
    height_ = mode_.vdisplay;
    connector_ = connectorId;

    drmModeRes* res = api.drmModeGetResources(fd);
    if (!res || res->count_crtcs <= 0) {
      log::error("the leased panel has no CRTC");
      if (res) api.drmModeFreeResources(res);
      return false;
    }
    int crtcIndex = 0;
    if (drmModeConnector* c = api.drmModeGetConnector(fd, connectorId)) {
      const u32 encoderId = c->encoder_id ? c->encoder_id : (c->count_encoders > 0 ? static_cast<u32>(c->encoders[0]) : 0);
      if (drmModeEncoder* e = encoderId ? api.drmModeGetEncoder(fd, encoderId) : nullptr) {
        bool found = false;
        for (int i = 0; i < res->count_crtcs && e->crtc_id; ++i)
          if (res->crtcs[i] == e->crtc_id) crtcIndex = i, found = true;
        for (int i = 0; i < res->count_crtcs && !found; ++i)
          if (e->possible_crtcs & (1u << i)) {
            crtcIndex = i;
            break;
          }
        api.drmModeFreeEncoder(e);
      }
      api.drmModeFreeConnector(c);
    }
    crtc_ = res->crtcs[crtcIndex];
    api.drmModeFreeResources(res);

    drmModePlaneRes* planes = api.drmModeGetPlaneResources(fd);
    for (u32 i = 0; planes && i < planes->count_planes; ++i)
      if (drmModePlane* p = api.drmModeGetPlane(fd, planes->planes[i])) {
        if (p->possible_crtcs & (1u << crtcIndex)) {
          // (the primary plane, which can show the whole screen, if there is a choice)
          u64 type = 0;
          if (drmModeObjectProperties* props = api.drmModeObjectGetProperties(fd, p->plane_id, DRM_MODE_OBJECT_PLANE)) {
            const u32 typeProp = propertyId(fd, p->plane_id, DRM_MODE_OBJECT_PLANE, "type");
            for (u32 k = 0; k < props->count_props; ++k)
              if (props->props[k] == typeProp) type = props->prop_values[k];
            api.drmModeFreeObjectProperties(props);
          }
          if (type == DRM_PLANE_TYPE_PRIMARY && !plane_) plane_ = p->plane_id;
          else if (!fallback_) fallback_ = p->plane_id;
        }
        api.drmModeFreePlane(p);
      }
    if (planes) api.drmModeFreePlaneResources(planes);
    if (!plane_) plane_ = fallback_;
    if (!plane_) {
      log::error("the leased panel has no plane to draw on");
      return false;
    }

    // How the panel is mounted, which the picture is turned to meet: the connector's own word for it,
    // or ENCORE_SECOND_SCREEN_ROTATION in degrees.
    const std::string orientation = enumValue(fd, connectorId, DRM_MODE_OBJECT_CONNECTOR, "panel orientation");
    int degrees = orientation == "Left Side Up" ? 90 : orientation == "Upside Down" ? 180 : orientation == "Right Side Up" ? 270 : 0;
    if (const char* forced = std::getenv("ENCORE_SECOND_SCREEN_ROTATION"); forced && *forced) degrees = std::atoi(forced);
    turn_ = turnFromDegrees(degrees);

    drm_mode_create_dumb create{};
    create.width = width_;
    create.height = height_;
    create.bpp = 32;
    if (api.drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) != 0) {
      log::error("the leased panel: no buffer could be made");
      return false;
    }
    handle_ = create.handle;
    pitch_ = create.pitch;
    size_ = create.size;
    const u32 handles[4] = {handle_, 0, 0, 0}, pitches[4] = {pitch_, 0, 0, 0}, offsets[4] = {0, 0, 0, 0};
    if (api.drmModeAddFB2(fd, width_, height_, DRM_FORMAT_XRGB8888, handles, pitches, offsets, &fb_, 0) != 0) {
      log::error("the leased panel: the buffer cannot be shown");
      return false;
    }
    drm_mode_map_dumb map{};
    map.handle = handle_;
    if (api.drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) != 0) return false;
    void* mapped = mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd, static_cast<off_t>(map.offset));
    if (mapped == MAP_FAILED) return false;
    map_ = static_cast<u32*>(mapped);
    std::memset(map_, 0, size_);

    if (api.drmModeCreatePropertyBlob(fd, &mode_, sizeof(mode_), &blob_) != 0) return false;
    drmModeAtomicReq* req = api.drmModeAtomicAlloc();
    const auto add = [&](u32 object, u32 type, const char* name, u64 value) {
      if (const u32 id = propertyId(fd, object, type, name)) api.drmModeAtomicAddProperty(req, object, id, value);
    };
    add(connector_, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID", crtc_);
    add(crtc_, DRM_MODE_OBJECT_CRTC, "MODE_ID", blob_);
    add(crtc_, DRM_MODE_OBJECT_CRTC, "ACTIVE", 1);
    add(plane_, DRM_MODE_OBJECT_PLANE, "FB_ID", fb_);
    add(plane_, DRM_MODE_OBJECT_PLANE, "CRTC_ID", crtc_);
    add(plane_, DRM_MODE_OBJECT_PLANE, "SRC_X", 0);
    add(plane_, DRM_MODE_OBJECT_PLANE, "SRC_Y", 0);
    add(plane_, DRM_MODE_OBJECT_PLANE, "SRC_W", static_cast<u64>(width_) << 16);
    add(plane_, DRM_MODE_OBJECT_PLANE, "SRC_H", static_cast<u64>(height_) << 16);
    add(plane_, DRM_MODE_OBJECT_PLANE, "CRTC_X", 0);
    add(plane_, DRM_MODE_OBJECT_PLANE, "CRTC_Y", 0);
    add(plane_, DRM_MODE_OBJECT_PLANE, "CRTC_W", width_);
    add(plane_, DRM_MODE_OBJECT_PLANE, "CRTC_H", height_);
    const int r = api.drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, nullptr);
    api.drmModeAtomicFree(req);
    if (r != 0) {
      log::error(std::string("the leased panel: the mode could not be set (") + std::strerror(-r) + ")");
      return false;
    }
    log::info("the dot display on the leased second panel (" + std::to_string(width_) + " by " + std::to_string(height_) + ", turned " +
              std::to_string(degrees) + " degrees)");
    return true;
  }

  void show(const DotBoard& display, const DotBoard& numbers) override {
    if (!alive()) return;
    // (the picture is drawn again only when it has changed)
    if (drawn_ && same(display.dots, shownDisplay_) && same(numbers.dots, shownNumbers_)) return;
    shownDisplay_ = display.dots;
    shownNumbers_ = numbers.dots;
    drawn_ = true;
    drawBoardsInto(map_, pitch_ / 4, width_, height_, turn_, display, numbers);
    // ENCORE_SECOND_SCREEN_DUMP=<file.png>: the panel's picture kept as a file, to look at without the panel
    if (const char* dump = std::getenv("ENCORE_SECOND_SCREEN_DUMP"); dump && *dump) {
      std::vector<u8> rgb(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 3);
      for (int y = 0; y < height_; ++y)
        for (int x = 0; x < width_; ++x) {
          const u32 p = map_[static_cast<std::size_t>(y) * (pitch_ / 4) + static_cast<std::size_t>(x)];
          u8* out = &rgb[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x)) * 3];
          out[0] = static_cast<u8>(p >> 16), out[1] = static_cast<u8>(p >> 8), out[2] = static_cast<u8>(p);
        }
      writeRgbPng(dump, rgb.data(), width_, height_);
    }
  }

  bool alive() override { return wl_->pump(0) && !wl_->finished; }

 private:
  std::unique_ptr<Wayland> wl_;
  drmModeModeInfo mode_{};
  u32 connector_ = 0, crtc_ = 0, plane_ = 0, fallback_ = 0, handle_ = 0, pitch_ = 0, fb_ = 0, blob_ = 0;
  std::size_t size_ = 0;
  int width_ = 0, height_ = 0;
  u32* map_ = nullptr;
  Turn turn_ = Turn::None;
  std::vector<Rgb> shownDisplay_, shownNumbers_;
  bool drawn_ = false;
};

}  // namespace

bool leaseMayBeOffered() {
  const char* gamescope = std::getenv("GAMESCOPE_WAYLAND_DISPLAY");
  const char* wayland = std::getenv("WAYLAND_DISPLAY");
  return (gamescope && *gamescope) || (wayland && *wayland);
}

std::unique_ptr<DotScreen> openLeasedDotScreen() {
  if (!loadApi()) {
    log::info("the second panel: libwayland-client or libdrm cannot be opened");
    return nullptr;
  }
  auto wl = std::make_unique<Wayland>();
  // Under gamescope, the game's own Wayland session may be another than the desktop's.
  const char* socket = std::getenv("GAMESCOPE_WAYLAND_DISPLAY");
  wl->display = api.wl_display_connect(socket && *socket ? socket : nullptr);
  if (!wl->display) return nullptr;  // (not a Wayland session: nothing to say)
  wl_argument none[1] = {};
  none[0].o = nullptr;
  wl->registry = marshal(wl->display, 1, api.registryInterface, 0, none);  // (wl_display.get_registry)
  listen(wl->registry, kRegistry, wl.get());
  for (int round = 0; round < 3; ++round)
    if (!wl->sync(1500)) {
      log::info("the second panel: the compositor does not answer");
      return nullptr;
    }
  if (wl->devices.empty()) {
    log::info("the second panel: the compositor does not lease displays");
    return nullptr;
  }
  // The first connector offered, or the one named in ENCORE_SECOND_SCREEN_CONNECTOR.
  const char* wanted = std::getenv("ENCORE_SECOND_SCREEN_CONNECTOR");
  Device* device = nullptr;
  Offer* offer = nullptr;
  std::string offered;
  for (Device* d : wl->devices)
    for (Offer* o : d->offers) {
      if (o->withdrawn) continue;
      offered += (offered.empty() ? "" : ", ") + o->name;
      if (!offer && (!wanted || !*wanted || o->name == wanted)) {
        device = d;
        offer = o;
      }
    }
  if (!offer) {
    log::info(offered.empty() ? "the second panel: no display is offered for lease" : "the second panel: no offered display is the one asked for (" + offered + ")");
    return nullptr;
  }
  log::info("the second panel: leasing " + offer->name + " (offered: " + offered + ")");
  wl_argument newObject[1] = {}, connector[1] = {};
  newObject[0].o = nullptr;
  connector[0].o = reinterpret_cast<wl_object*>(offer->proxy);
  wl_proxy* request = marshal(device->proxy, 0, &leaseRequestInterface, 0, newObject);  // (create_lease_request)
  marshal(request, 0, nullptr, 0, connector);                                           // (request_connector)
  wl->lease = marshal(request, 1, &leaseInterface, WL_MARSHAL_FLAG_DESTROY, newObject);  // (submit)
  listen(wl->lease, kLease, wl.get());
  for (int waited = 0; wl->leaseFd < 0 && !wl->finished && waited < 3000; waited += 100)
    if (!wl->pump(100)) break;
  if (wl->leaseFd < 0) {
    log::error("the second panel: the lease was refused");
    return nullptr;
  }
  const u32 connectorId = offer->id;
  auto screen = std::make_unique<LeasedScreen>(std::move(wl));
  if (!screen->start(connectorId)) return nullptr;
  return screen;
}

}  // namespace encore

#endif  // ENCORE_DRM_LEASE
