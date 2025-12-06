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

// This file contains a number of HTTP and HTML parsing routines
// that come in useful throughput the assignment.

#include "./HttpUtils.h"

#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>  // contains PATH_MAX
#include <netdb.h>
#include <boost/algorithm/string/replace.hpp>
#include <boost/algorithm/string.hpp>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>  // contains realpath()
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cstdint>
#include <iostream>
#include <map>
#include <string>
#include <vector>
#include <utility>

using boost::algorithm::replace_all;
using std::cerr;
using std::endl;
using std::map;
using std::pair;
using std::string;
using std::vector;

namespace hw4 {

bool IsPathSafe(const string &root_dir, const string &test_file) {
  // rootdir is a directory path. testfile is a path to a file.
  // return whether or not testfile is within rootdir.
  // Be sure that your code handles the case when"." and ".."
  // are found in the path for testfile.
  //
  // (HINT: It can be tricky to handle all of the cases where "."
  // and ".." show up in the passed in file paths. It would be easier
  // to just handle the absolute paths for the files (no "." or "..").
  // You may want to see if there is a C function that gets the absolute
  // path of a file.)

  // STEP 1
  // declare a char array for the absolute path of the file and root dir
  // Set and initial length of ABSOLUTE PATH MAXIMUM
  char absolute_file_path[PATH_MAX];
  char absolute_dir_path[PATH_MAX];
  // verify that we can get the absolute path name, use c_str()
  // because of pesky realpath() requirements
  if (realpath(test_file.c_str(), absolute_file_path) == NULL) {
    std::cout << "Couldn't find FILE abs path" << endl;
    return false;
  }
  if (realpath(root_dir.c_str(), absolute_dir_path) == NULL) {
    std::cout << "Couldn't find root dir abs path" << endl;
    return false;
  }
  // if the absolute path contains the root_dir, then the test_file is safe!
  // at first I thought I could just search if absolute_file_path
  // contained the name of the root dir, but there could be a case
  // where it has the same name as the rot dir but its on a different path
  // ex: ROOT DIR ABS -> /home/users/peter/work/root_dir
  //     TEST FILE ABS -> /home/users/peter/school/root_dir/test_file
  // this woudl not be within the root_dir, despite similar names, I doubt
  // this would come up but it is a sanity thing
  // First make a string of both for easier manipulation
  string absolute_file(absolute_file_path);
  string absolute_dir(absolute_dir_path);
  if (absolute_file.find(absolute_dir) != 0) {
    // the index of the root dir's abs path should be 0
    return false;
  }
  // FURTHERMORE check that it's a proper subdirectory
  // ex:  root = "/home/users/foo" and
  //      test_file = "/home/users/foobar/test_file"
  // should not match, the next character after root should be "/"
  if (absolute_file.length() <= absolute_dir.length() ||
      absolute_file[absolute_dir.length()] != '/') {
    // so either the length of the file's absolute path was
    // less or the next char wasn't '/' so return false
    return false;
  }
  // passed all of the tests, return true!
  return true;
}

string EscapeHtml(const string &from) {
  string ret = from;
  // Read through the passed in string, and replace any unsafe
  // html tokens with the proper escape codes. The characters
  // that need to be escaped in HTML are the same five as those
  // that need to be escaped for XML documents. You can see an
  // example in the comment for this function in HttpUtils.h and
  // the rest of the characters that need to be replaced can be
  // looked up online.

  // STEP 2
  // from my research online the 5 escape characters and their
  // respective escapes are:
  // Character | Escape
  //      &    | &amp;
  //      <    | &lt;
  //      >    | &gt;
  //      "    | &quot;
  //      '    | &apos;
  // since & is used in all of the escape characters, we have to replace
  // all of the &'s first, then we can go in any order
  // this is to prevent "<" -> parse "<" -> "&lt;" -> parse "&" -> "&amp;lt;"
  // Define the following strings to avoid using magic numbers and
  // can just call escapestr_name.length() for incrementing pos in
  // the below loops
  string amp = "&amp;";
  string lt = "&lt;";
  string gt = "&gt;";
  string quot = "&quot;";
  string apos = "&apos;";
  // while we still find "&" in ret, replace() the 1 char
  // there with "&amp;", then increment pos so when we search
  // use ret.find() we can use pos as the starting index for
  // the substring to search in
  size_t pos = 0;
  while ((pos = ret.find("&", pos)) != string::npos) {
    ret.replace(pos, 1, amp);
    pos += amp.length();
  }
  // same implementation logic as above, just for the "<" character
  pos = 0;
  while ((pos = ret.find("<", pos)) != string::npos) {
    ret.replace(pos, 1, lt);
    pos += lt.length();
  }
  // loop for ">" character
  pos = 0;
  while ((pos = ret.find(">", pos)) != string::npos) {
    ret.replace(pos, 1, gt);
    pos += gt.length();
  }
  // loop for " " " (quotation) character
  pos = 0;
  while ((pos = ret.find("\"", pos)) != string::npos) {
    ret.replace(pos, 1, quot);
    pos += quot.length();
  }
  // loop for "'" character
  pos = 0;
  while ((pos = ret.find("'", pos)) != string::npos) {
    ret.replace(pos, 1, apos);
    pos += apos.length();
  }
  // finally after all of the parsing, can return ret
  return ret;
}

// Look for a "%XY" token in the string, where XY is a
// hex number.  Replace the token with the appropriate ASCII
// character, but only if 32 <= dec(XY) <= 127.
string URIDecode(const string &from) {
  string retstr;

  // Loop through the characters in the string.
  for (unsigned int pos = 0; pos < from.length(); pos++) {
    // note: use pos+n<from.length() instead of pos<from.length-n
    // to avoid overflow problems with unsigned int values
    char c1 = from[pos];
    char c2 = (pos+1 < from.length()) ? toupper(from[pos+1]) : ' ';
    char c3 = (pos+2 < from.length()) ? toupper(from[pos+2]) : ' ';

    // Special case the '+' for old encoders.
    if (c1 == '+') {
      retstr.append(1, ' ');
      continue;
    }

    // Is this an escape sequence?
    if (c1 != '%') {
      retstr.append(1, c1);
      continue;
    }

    // Yes.  Are the next two characters hex digits?
    if (!((('0' <= c2) && (c2 <= '9')) ||
          (('A' <= c2) && (c2 <= 'F')))) {
      retstr.append(1, c1);
      continue;
    }
    if (!((('0' <= c3) && (c3 <= '9')) ||
           (('A' <= c3) && (c3 <= 'F')))) {
      retstr.append(1, c1);
      continue;
    }

    // Yes.  Convert to an index, which we can use in the
    // ascii table (aka a "code").
    int8_t code = 0;
    if (c2 >= 'A') {
      code = 16 * (10 + (c2 - 'A'));
    } else {
      code = 16 * (c2 - '0');
    }
    if (c3 >= 'A') {
      code += 10 + (c3 - 'A');
    } else {
      code += (c3 - '0');
    }

    // Is the code reasonable?
    if (code < 32 || code > 127) {
      retstr.append(1, c1);
      continue;
    }

    // Great!  Convert and append.
    retstr.append(1, code);
    pos += 2;
  }
  return retstr;
}

void URLParser::Parse(const string &url) {
  url_ = url;

  // Split the URL into the path and the args components.
  vector<string> ps;
  boost::split(ps, url, boost::is_any_of("?"));
  if (ps.size() < 1)
    return;

  // Store the URI-decoded path.
  path_ = URIDecode(ps[0]);

  if (ps.size() < 2)
    return;

  // Split the args into each field=val; chunk.
  vector<string> vals;
  boost::split(vals, ps[1], boost::is_any_of("&"));

  // Iterate through the chunks.
  for (unsigned int i = 0; i < vals.size(); i++) {
    // Split the chunk into field, value.
    string val = vals[i];
    vector<string> fv;
    boost::split(fv, val, boost::is_any_of("="));
    if (fv.size() == 2) {
      // Add the field, value to the args_ map.
      args_[URIDecode(fv[0])] = URIDecode(fv[1]);
    }
  }
}

uint16_t GetRandPort() {
  uint16_t portnum = 10000;
  portnum += ((uint16_t) getpid()) % 25000;
  portnum += ((uint16_t) rand()) % 5000;  // NOLINT(runtime/threadsafe_fn)
  return portnum;
}

int WrappedRead(int fd, unsigned char *buf, int read_len) {
  int res;
  while (1) {
    res = read(fd, buf, read_len);
    if (res == -1) {
      if ((errno == EAGAIN) || (errno == EINTR))
        continue;
    }
    break;
  }
  return res;
}

int WrappedWrite(int fd, const unsigned char *buf, int write_len) {
  int res, written_so_far = 0;

  while (written_so_far < write_len) {
    res = write(fd, buf + written_so_far, write_len - written_so_far);
    if (res == -1) {
      if ((errno == EAGAIN) || (errno == EINTR))
        continue;
      break;
    }
    if (res == 0)
      break;
    written_so_far += res;
  }
  return written_so_far;
}

bool ConnectToServer(const string &host_name, uint16_t port_num,
                     int *client_fd) {
  struct addrinfo hints;
  struct addrinfo *results;
  struct addrinfo *r;
  int client_sock, ret_val;
  char port_str[10];

  // Convert the port number to a C-style string.
  snprintf(port_str, sizeof(port_str), "%hu", port_num);

  // Zero out the hints data structure using memset.
  memset(&hints, 0, sizeof(hints));

  // Indicate we're happy with either AF_INET or AF_INET6 addresses.
  hints.ai_family = AF_UNSPEC;

  // Constrain the answers to SOCK_STREAM addresses.
  hints.ai_socktype = SOCK_STREAM;

  // Do the lookup.
  if ((ret_val = getaddrinfo(host_name.c_str(),
                            port_str,
                            &hints,
                            &results)) != 0) {
    cerr << "getaddrinfo failed: ";
    cerr << gai_strerror(ret_val) << endl;
    return false;
  }

  // Loop through, trying each out until one succeeds.
  for (r = results; r != nullptr; r = r->ai_next) {
    // Try manufacturing the socket.
    if ((client_sock = socket(r->ai_family, SOCK_STREAM, 0)) == -1) {
      continue;
    }
    // Try connecting to the peer.
    if (connect(client_sock, r->ai_addr, r->ai_addrlen) == -1) {
      continue;
    }
    *client_fd = client_sock;
    freeaddrinfo(results);
    return true;
  }
  freeaddrinfo(results);
  return false;
}

}  // namespace hw4

