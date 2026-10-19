/*****************************************************************************
 *
 * @file server.h
 * @author B. Landis
 * @date 2026-10-19
 *
 * @details
 * This file serves as our logic simulator server side code. This will handle
 * the connection between clients when users open a collaborative work space.
 *
 *****************************************************************************/

#pragma once

#include <sys/socket.h>
#include <unistd.h>
#include <utility>

class Socket
{
  public:
    explicit Socket(int fd = -1) : fd_(fd) {}
    ~Socket() { if (fd_ >= 0) close(fd_); }

    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    Socket(Socket&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    Socket& operator=(Socket&& other) noexcept
    {
      if (this != &other)
      {
        if (fd_ >= 0) close(fd_);
        fd_ = std::exchange(other.fd_, -1);
      }
      return *this;
    }

    int get() const { return fd_; }
  private:
    int fd_;
};
