#pragma once
#include "planeslate/domain.hpp"

namespace planeslate::ports {
struct TouchSample {
    int x; int y; bool pressed; Millis at;
    unsigned contacts=1;
    int x2=0,y2=0;
    unsigned id=0,id2=0;
};
class Display {
public:
    virtual ~Display() = default;
    virtual bool initialize() = 0;
    virtual bool flush(unsigned x, unsigned y, unsigned width, unsigned height, const std::uint16_t* pixels) = 0;
    virtual void brightness(unsigned percent) = 0;
    virtual void sleep(bool enabled) = 0;
};
class Touch {
public:
    virtual ~Touch() = default;
    virtual std::optional<TouchSample> read() = 0;
};
class Storage {
public:
    virtual ~Storage() = default;
    virtual bool mounted() const = 0;
    virtual bool read(const std::string& path, std::size_t offset, void* destination, std::size_t size) = 0;
    // A successful commit must survive restart. Implementations retain a valid previous generation.
    virtual bool commit(const std::string& path, const void* data, std::size_t size) = 0;
};
class Clock {
public:
    virtual ~Clock() = default;
    virtual Millis monotonic() const = 0;
    virtual std::optional<std::int64_t> utc_seconds() const = 0;
};
class Network {
public:
    virtual ~Network() = default;
    virtual bool connected() const = 0;
    virtual void setup_access_point() = 0;
    virtual void connect_saved() = 0;
};
} // namespace planeslate::ports
