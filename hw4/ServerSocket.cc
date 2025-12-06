/*
 * Copyright ©2025 Chris Thachuk & Naomi Alterman.  All rights reserved.
 * Permission is hereby granted to students registered for University of
 * Washington CSE 333 for use solely during Autumn Quarter 2025 for
 * purposes of the course.  No other use, copying, distribution, or
 * modification is permitted without prior written consent. Copyrights
 * for third-party components of this work must be honored.  Instructors
 * interested in reusing these course materials should contact the
 * author.
 */

#include <stdio.h>       // for snprintf()
#include <unistd.h>      // for close(), fcntl()
#include <sys/types.h>   // for socket(), getaddrinfo(), etc.
#include <sys/socket.h>  // for socket(), getaddrinfo(), etc.
#include <arpa/inet.h>   // for inet_ntop()
#include <netdb.h>       // for getaddrinfo()
#include <errno.h>       // for errno, used by strerror()
#include <string.h>      // for memset, strerror()
#include <iostream>      // for std::cerr, etc.

#include "./ServerSocket.h"

extern "C" {
  #include "libhw1/CSE333.h"
}

using std::string;

namespace hw4 {

ServerSocket::ServerSocket(uint16_t port) {
  port_ = port;
  listen_sock_fd_ = -1;
}

ServerSocket::~ServerSocket() {
  // Close the listening socket if it's not zero.  The rest of this
  // class will make sure to zero out the socket if it is closed
  // elsewhere.
  if (listen_sock_fd_ != -1)
    close(listen_sock_fd_);
  listen_sock_fd_ = -1;
}


bool ServerSocket::BindAndListen(int ai_family, int *const listen_fd) {
  // Use "getaddrinfo," "socket," "bind," and "listen" to
  // create a listening socket on port port_.  Return the
  // listening socket through the output parameter "listen_fd"
  // and set the ServerSocket data member "listen_sock_fd_"

  // STEP 1:
  // populate the hints addrinfo struct similar to server_bind_listen.cc
  struct addrinfo hints;
  memset(&hints, 0, sizeof(struct addrinfo));
  hints.ai_family = ai_family;
  hints.ai_socktype = SOCK_STREAM;  // stream
  hints.ai_flags = AI_PASSIVE;      // use wildcard "in6addr_any" address
  hints.ai_protocol = IPPROTO_TCP;  // tcp protocol
  // need string representation of port for getaddrinfo()
  string port_string = std::to_string(port_);
  struct addrinfo *result;
  // NOTE: need .c_str() because getaddrinfo() expects const char*
  int res = getaddrinfo(nullptr, port_string.c_str(), &hints, &result);
  // Did addrinfo() fail?
  if (res != 0) {
    std::cerr << "getaddrinfo() failed: ";
    std::cerr << gai_strerror(res) << std::endl;
    return false;
  }
  // delcare a socket_fd, and then loop through the returned address structures
  // and attempt to create a socket a bind to one
  int socket_fd = -1;
  for (struct addrinfo* rp = result; rp != nullptr; rp = rp->ai_next) {
    socket_fd = socket(rp->ai_family,
                       rp->ai_socktype,
                       rp->ai_protocol);
    if (socket_fd == -1) {
      // Creating this socket failed.  So, loop to the next returned
      // result and try again.
      std::cerr << "socket() failed: " << strerror(errno) << std::endl;
      continue;
    }
    // Configure the socket; we're setting a socket "option."  In
    // particular, we set "SO_REUSEADDR", which tells the TCP stack
    // so make the port we bind to available again as soon as we
    // exit, rather than waiting for a few tens of seconds to recycle it.
    int optval = 1;
    setsockopt(socket_fd, SOL_SOCKET, SO_REUSEADDR,
               &optval, sizeof(optval));
    if (bind(socket_fd, rp->ai_addr, rp->ai_addrlen) == 0) {
      // Bind worked! set sock_family_
      sock_family_ = rp->ai_family;
      break;
    }
    // couldn't bind, close this socket_fd, and try again
    close(socket_fd);
    socket_fd = -1;
  }
  // free struct returned by getaddrinfo()
  freeaddrinfo(result);
  // if socket_fd == -1 then the for loop above didn't work
  if (socket_fd == -1) {
    std::cerr << "Couldn't bind to any addresses." << std::endl;
    return false;
  }
  // Success. Tell the OS that we want this to be a listening socket.
  if (listen(socket_fd, SOMAXCONN) != 0) {
    // listen didn't work, print error messages, close, and return false
    std::cerr << "Failed to mark socket as listening: ";
    std::cerr << strerror(errno) << std::endl;
    close(socket_fd);
    return false;
  }
  // set listen_sock_fd_ field and return value through *listen_fd
  listen_sock_fd_ = socket_fd;
  *listen_fd = socket_fd;
  return true;
}

bool ServerSocket::Accept(int *const accepted_fd,
                          string *const client_addr,
                          uint16_t *const client_port,
                          string *const client_dns_name,
                          string *const server_addr,
                          string *const server_dns_name) const {
  // STEP 2:
  // create a sockaddr_storage struct, make a socklen-t, and an int for the
  // client_fd, then proceed to
  struct sockaddr_storage caddr;
  socklen_t caddr_len = sizeof(caddr);
  int client_fd;
  // keep looping incase errno is fixable, if not return false,
  // but assign accept()'s value into client_fd
  while (1) {
    client_fd = accept(listen_sock_fd_,
                         reinterpret_cast<struct sockaddr *>(&caddr),
                         &caddr_len);
    // if there was a failure on accept, check
    if (client_fd < 0) {
      if ((errno == EINTR) || (errno == EAGAIN) || (errno == EWOULDBLOCK)) {
        continue;
      }
      std::cerr << "Failure on accept: " << strerror(errno) << std::endl;
      return false;
    }
    // indicative of success, can break
    break;
  }
  // return the client_fd through the accepted_fd
  *accepted_fd = client_fd;
  // now get the client address and port:
  if (caddr.ss_family == AF_INET) {
    // client address is IPv4, largely lifted fromerver_accept_rw_close.cc
    char astring[INET_ADDRSTRLEN];
    struct sockaddr_in *in4 = reinterpret_cast<struct sockaddr_in *>(&caddr);
    // get client's printable ip address and put it in astring
    inet_ntop(AF_INET, &(in4->sin_addr), astring, INET_ADDRSTRLEN);
    // pass readable ip address (astring) to cient_addr, and convert the
    // network byte order in4->sinport to a host short and pass it through
    // client port
    *client_addr = astring;
    *client_port = ntohs(in4->sin_port);
  } else {
    // client address is IPv6, same as above, just switch out constants
    char astring6[INET6_ADDRSTRLEN];
    struct sockaddr_in6 *in6 = reinterpret_cast<struct sockaddr_in6 *>(&caddr);
    // get client's printable ip address and put it in astring6
    inet_ntop(AF_INET6, &(in6->sin6_addr), astring6, INET6_ADDRSTRLEN);
    *client_addr = astring6;
    *client_port = ntohs(in6->sin6_port);
  }

  // get client DNS name
  char client_host_name[1024];
  if (getnameinfo(reinterpret_cast<struct sockaddr*>(&caddr),
                 caddr_len, client_host_name, 1024, nullptr, 0, 0) != 0) {
    // The DNS reverse lookup didn't work, so just return the IP address
    *client_dns_name = *client_addr;
  } else {
    // worked! set the dns name
    *client_dns_name = client_host_name;
  }
  // get server address and DNS name
  char server_host_name[1024];
  if (sock_family_ == AF_INET) {
    // lifted from class example, This is a for a server using
    // an IPv4 address
    struct sockaddr_in server;
    socklen_t server_len = sizeof(server);
    char addrbuf[INET_ADDRSTRLEN];
    getsockname(client_fd, (struct sockaddr *) &server, &server_len);
    inet_ntop(AF_INET, &server.sin_addr, addrbuf, INET_ADDRSTRLEN);
    // return the addrbuf (containing the address) through *server_addr param
    *server_addr = addrbuf;
    // attempt a reverse DNS lookup
    if (getnameinfo((const struct sockaddr*) &server,
                   server_len, server_host_name, 1024, nullptr, 0, 0) != 0) {
      // return the IP address, as reverse lookup didn't work
      *server_dns_name = *server_addr;
    } else {
      // yay it worked, return the name
      *server_dns_name = server_host_name;
    }
  } else {
    // we are using an IPv6 address, slightly different format
    struct sockaddr_in6 server;
    socklen_t server_len = sizeof(server);
    char addrbuf[INET6_ADDRSTRLEN];
    getsockname(client_fd, (struct sockaddr *) &server, &server_len);
    inet_ntop(AF_INET6, &server.sin6_addr, addrbuf, INET6_ADDRSTRLEN);
    // return the addrbuf (containing the address) through *server_addr param
    *server_addr = addrbuf;
    // attempt a reverse DNS lookup
    if (getnameinfo((const struct sockaddr*) &server,
                   server_len, server_host_name, 1024, nullptr, 0, 0) != 0) {
      // return the IP address, as reverse lookup didn't work
      *server_dns_name = *server_addr;
    } else {
      // yay it worked, return the name
      *server_dns_name = server_host_name;
    }
  }
  // returned all parameters through inputs, and accept was successful,
  // can now return true!
  return true;
}

}  // namespace hw4
