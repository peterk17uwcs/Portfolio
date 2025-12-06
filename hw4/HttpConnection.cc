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

#include <stdint.h>
#include <boost/algorithm/string.hpp>
#include <boost/lexical_cast.hpp>
#include <map>
#include <string>
#include <vector>

#include "./HttpRequest.h"
#include "./HttpUtils.h"
#include "./HttpConnection.h"

using std::map;
using std::string;
using std::vector;
#define BUFLEN 1024

namespace hw4 {

static const char *kHeaderEnd = "\r\n\r\n";
static const int kHeaderEndLen = 4;

bool HttpConnection::GetNextRequest(HttpRequest *const request) {
  // Use WrappedRead from HttpUtils.cc to read bytes from the files into
  // private buffer_ variable. Keep reading until:
  // 1. The connection drops
  // 2. You see a "\r\n\r\n" indicating the end of the request header.
  //
  // Hint: Try and read in a large amount of bytes each time you call
  // WrappedRead.
  //
  // After reading complete request header, use ParseRequest() to parse into
  // an HttpRequest and save to the output parameter request.
  //
  // Important note: Clients may send back-to-back requests on the same socket.
  // This means WrappedRead may also end up reading more than one request.
  // Make sure to save anything you read after "\r\n\r\n" in buffer_ for the
  // next time the caller invokes GetNextRequest()!

  // STEP 1:
  while (1) {
    // first check if there is a complete request already in the buffer_
    // in case there were back-to-back requests
    size_t pos = buffer_.find(kHeaderEnd);
    // if the termination character isn't found it returns
    // string::npos, so we will compare
    if (pos != string::npos) {
      // found it! return the substring up until pos
      string request_string = buffer_.substr(0, pos);
      // now move buffer_ 4 chars past pos (to go past \r\n\r\n)
      // and leave it for the next time the caller invokes GetNextRequest
      buffer_ = buffer_.substr(pos+kHeaderEndLen);
      // parse via ParseRequest and save it to output parameter *request
      *request = ParseRequest(request_string);
      // good to return true!
      return true;
    }
    // termination character wasn't found, so a complete request hasn't been
    // formed yet, read more bytes using WrappedRead
    unsigned char buf[BUFLEN];
    int bytes_read = WrappedRead(fd_, buf, BUFLEN);
    if (bytes_read <= 0) {
      // connection must've been closed or read error
      return false;
    }
    // else we append what we read to buffer_ and see if
    // we have a complete request yet
    buffer_ += string(reinterpret_cast<char*>(buf), bytes_read);
  }
  // IF we somehow get out here(it won't happen) we will return false
  return false;
}

bool HttpConnection::WriteResponse(const HttpResponse &response) const {
  // We use a reinterpret_cast<> to cast between unrelated pointer types, and
  // a static_cast<> to perform a conversion from an unsigned type to its
  // corresponding signed one.
  string str = response.GenerateResponseString();
  int res = WrappedWrite(fd_,
                         reinterpret_cast<const unsigned char*>(str.c_str()),
                         str.length());

  if (res != static_cast<int>(str.length()))
    return false;
  return true;
}

HttpRequest HttpConnection::ParseRequest(const string &request) const {
  HttpRequest req("/");  // by default, get "/".

  // Plan for STEP 2:
  // 1. Split the request into different lines (split on "\r\n").
  // 2. Extract the URI from the first line and store it in req.URI.
  // 3. For the rest of the lines in the request, track the header name and
  //    value and store them in req.headers_ (e.g. HttpRequest::AddHeader).
  //
  // Hint: Take a look at HttpRequest.h for details about the HTTP header
  // format that you need to parse.
  //
  // You'll probably want to look up boost functions for:
  // - Splitting a string into lines on a "\r\n" delimiter
  // - Trimming whitespace from the end of a string
  // - Converting a string to lowercase.
  //
  // Note: If a header is malformed, skip that line.

  // STEP 2:
  vector<string> request_lines;
  // use the very nice boost library to split into lines
  // based off of \r\n, put the lines into request_lines
  // from request, based on the delimiter "\r\n",
  // we set token_compress_on so that \r\n and \r\n\r\n are
  // treated difrernetly, this shouldn't ever occur in our
  // code since we form the requests, but still good to have
  boost::split(request_lines, request, boost::is_any_of("\r\n"),
               boost::token_compress_off);
  // make sure we have at least one request
  if (request_lines.empty()) {
    // if we don't just return the "/" req
    return req;
  }
  // create a vector of strings to contain the
  // different tokens for the first line of an HTTP request
  // ex: GET /foo/bar?baz=bam HTTP/1.1\r\n
  // Split on " " to get:
  //   Token 1: GET
  //   Token 2: /foo/bar?baz=bam
  //   Token 3: HTTP/1.1
  // (Obviously the \r\n wouldn't be in the line because of our split earlier)
  vector<string> first_line;
  // then split that line by " "
  boost::split(first_line, request_lines[0], boost::is_any_of(" "),
               boost::token_compress_off);
  // set the URI field in req via the set_uri() method with the
  // second token (first token will always be GET)
  req.set_uri(first_line[1]);
  // Parse remaining request_lines as header, vector.size()
  // returns a long unsigned int, so have to set i as a long uint
  for (long unsigned int i = 1; i < request_lines.size(); i++) {
    if (request_lines[i].empty()) {
      // an example of a weirdly malformed header, if its empty
      // adfter my parsing just skip it
      continue;
    }
    // not empty, try to parse it, find the index of
    // ":" in the header
    size_t colon_index = request_lines[i].find(":");
    if (colon_index == string::npos) {
      // malformed header, no ":", just skip it
      continue;
    }
    // extract the name and field based on ":" index
    string header_field = request_lines[i].substr(0, colon_index);
    string header_value = request_lines[i].substr(colon_index+1);
    // then trim the whitespace
    boost::trim(header_field);
    boost::trim(header_value);
    // now we can add the header into the headers_ map in request
    req.AddHeader(header_field, header_value);
  }
  // after this finally wraps up, return the req object with the uri_
  // set and the header_ map set
  return req;
}

}  // namespace hw4
