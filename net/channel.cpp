#include "channel.h"
#include "eventloop.h"
#include "details.h"
#include <cassert>

namespace net {
    Channel::Channel(EventLoop* loop, int fd) 
        : _loop(loop)
        , _fd(fd)
        , _events(kNoneEvent)
        , _revents(kNoneEvent)
        , _index(kNew)
        , _tied(false)
        , _eventHandling(false)
        , _addedToLoop(false) {
        // LOG_DEBUG("NEW Channel: %lu", (uint64_t)this);
    }
    Channel::~Channel() {
        assert(_eventHandling == false);
        assert(_addedToLoop == false);
        // LOG_DEBUG("DELETE Channel: %lu", (uint64_t)this);
    }
    void Channel::remove() {
        _loop->removeChannel(this);
        _addedToLoop = false;
    }
    void Channel::update() {
        _addedToLoop = true;
        _loop->updateChannel(this);
    }
}