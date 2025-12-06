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

#include <boost/algorithm/string.hpp>
#include <iostream>
#include <map>
#include <memory>
#include <vector>
#include <string>
#include <sstream>

#include "./FileReader.h"
#include "./HttpConnection.h"
#include "./HttpRequest.h"
#include "./HttpUtils.h"
#include "./HttpServer.h"
#include "./libhw3/QueryProcessor.h"

using std::cerr;
using std::cout;
using std::endl;
using std::list;
using std::map;
using std::string;
using std::stringstream;
using std::unique_ptr;
using std::vector;
#define STATIC 8

namespace hw4 {
///////////////////////////////////////////////////////////////////////////////
// Constants, internal helper functions
///////////////////////////////////////////////////////////////////////////////
// static
const int HttpServer::kNumThreads = 8;

static const char *kThreegleStr =
  "<html><head><title>333gle</title></head>\n"
  "<body>\n"
  "<center style=\"font-size:500%;\">\n"
  "<span style=\"position:relative;bottom:-0.33em;color:orange;\">3</span>"
    "<span style=\"color:red;\">3</span>"
    "<span style=\"color:gold;\">3</span>"
    "<span style=\"color:blue;\">g</span>"
    "<span style=\"color:green;\">l</span>"
    "<span style=\"color:red;\">e</span>\n"
  "</center>\n"
  "<p>\n"
  "<div style=\"height:20px;\"></div>\n"
  "<center>\n"
  "<form action=\"/query\" method=\"get\">\n"
  "<input type=\"text\" size=30 name=\"terms\" />\n"
  "<input type=\"submit\" value=\"Search\" />\n"
  "</form>\n"
  "</center><p>\n";

// This is the function that threads are dispatched into
// in order to process new client connections.
static void HttpServer_ThrFn(ThreadPool::Task *t);

// Given a request, produce a response.
static HttpResponse ProcessRequest(const HttpRequest &req,
                                   const string &base_dir,
                                   const list<string> &indices);

// Process a file request.
static HttpResponse ProcessFileRequest(const string &uri,
                                       const string &base_dir);

// Process a query request.
static HttpResponse ProcessQueryRequest(const string &uri,
                                        const list<string> &indices,
                                        const string &base_dir);

// Returns true if 's' starts with 'prefix'.
static bool StringStartsWith(const string &s, const string &prefix);

///////////////////////////////////////////////////////////////////////////////
// HttpServer
///////////////////////////////////////////////////////////////////////////////
bool HttpServer::Run(void) {
  // Create the server listening socket.
  int listen_fd;
  cout << "  creating and binding the listening socket..." << endl;
  if (!socket_.BindAndListen(AF_INET6, &listen_fd)) {
    cerr << endl << "Couldn't bind to the listening socket." << endl;
    return false;
  }

  // Spin, accepting connections and dispatching them.  Use a
  // threadpool to dispatch connections into their own thread.
  tp_.reset(new ThreadPool(kNumThreads));
  cout << "  accepting connections..." << endl << endl;
  while (!IsShuttingDown()) {
    // If the HST is successfully added to the threadpool, it'll (eventually)
    // get run and clean itself up.  But we need to manually delete it if
    // it doesn't get added.
    HttpServerTask *hst = new HttpServerTask(HttpServer_ThrFn, this);
    hst->base_dir = static_file_dir_path_;
    hst->indices = &indices_;

    if (!socket_.Accept(&hst->client_fd,
                        &hst->c_addr,
                        &hst->c_port,
                        &hst->c_dns,
                        &hst->s_addr,
                        &hst->s_dns)) {
      // The accept failed for some reason, so quit out of the server.  This
      // can happen when the `kill` command is used to shut down the server
      // instead of the more graceful /quitquitquit handler.
      delete hst;
      break;
    }

    // The accept succeeded; dispatch it to the workers.
    if (!tp_->Dispatch(hst)) {
      delete hst;
      break;
    }
  }
  return true;
}

void HttpServer::BeginShutdown() {
  Verify333(pthread_mutex_lock(&lock_) == 0);
  shutting_down_ = true;
  tp_->BeginShutdown();
  Verify333(pthread_mutex_unlock(&lock_) == 0);
}

bool HttpServer::IsShuttingDown() {
  bool retval;
  Verify333(pthread_mutex_lock(&lock_) == 0);
  retval = shutting_down_;
  Verify333(pthread_mutex_unlock(&lock_) == 0);
  return retval;
}

///////////////////////////////////////////////////////////////////////////////
// Internal helper functions
///////////////////////////////////////////////////////////////////////////////
static void HttpServer_ThrFn(ThreadPool::Task *t) {
  // Cast back our HttpServerTask structure with all of our new client's
  // information in it.  Since we the ones that created this object, we are
  // guaranteed that this is an instance of a HttpServerTask and, per Google's
  // Style Guide, can use a static_cast<> instead of a dynamic_cast<>.
  //
  // Note that, per the ThreadPool::Task API, it is the job of this function
  // to clean up the dynamically-allocated task object.
  unique_ptr<HttpServerTask> hst(static_cast<HttpServerTask*>(t));
  cout << "  client " << hst->c_dns << ":" << hst->c_port << " "
       << "(IP address " << hst->c_addr << ")" << " connected." << endl;

  // Read in the next request, process it, and write the response.

  // Use the HttpConnection class to read and process the next HTTP request
  // from our current client, then write out our response.  Recall that
  // multiple HTTP requests can be sent on the same TCP connection; we
  // need to keep the connection alive until the client sends a
  // "Connection: close\r\n" header; it is only after we finish processing
  // their request that we can shut down the connection and exit
  // this function.

  // STEP 1:
  // create an HTTP connection for client so we can use WriteReponse()
  // and GetNextRequest() for our client until they are done
  HttpConnection conn(hst->client_fd);
  HttpRequest rq;  // you should probably initialize this somehow
  // loop while not shutting down, or client hasn't lost connection
  // or explicitly stated to close the connection
  while (!hst->server_->IsShuttingDown()) {
    // first use the connection to pass the next request
    // through rq
    if (!conn.GetNextRequest(&rq)) {
      // the connection closed somehow, break
      break;
    }
    // If the client requested the server to shut down, do so.
    if (StringStartsWith(rq.uri(), "/quitquitquit")) {
      hst->server_->BeginShutdown();
      break;
    }
    // we have a valid request, ProcessRequest(), it will dispatch to the
    // correct way to handle it, and return a valid response
    HttpResponse res = ProcessRequest(rq, hst->base_dir, *(hst->indices));
    // then try to write the response to the client
    if (!conn.WriteResponse(res)) {
      // didn't work, something wrong with the client, break
      break;
    }
    // after a successful write, if the connection header == close,
    // then break and close the connection
    if (rq.GetHeaderValue("connection") == "close") {
      break;
    }
  }
  // manually close the connection and exit the function
  close(hst->client_fd);
}

static HttpResponse ProcessRequest(const HttpRequest &req,
                                   const string &base_dir,
                                   const list<string> &indices) {
  // Is the user asking for a static file?
  if (StringStartsWith(req.uri(), "/static/")) {
    return ProcessFileRequest(req.uri(), base_dir);
  }

  // The user must be asking for a query.
  return ProcessQueryRequest(req.uri(), indices, base_dir);
}

static HttpResponse ProcessFileRequest(const string &uri,
                                       const string &base_dir) {
  // The response we'll build up.
  HttpResponse ret;

  // Steps to follow:
  // 1. Use the URLParser class to figure out what file name
  //    the user is asking for. Note that we identify a request
  //    as a file request if the URI starts with '/static/'
  //
  // 2. Use the FileReader class to read the file into memory
  //
  // 3. Copy the file content into the ret.body
  //
  // 4. Depending on the file name suffix, set the response
  //    Content-type header as appropriate, e.g.,:
  //      --> for ".html" or ".htm", set to "text/html"
  //      --> for ".jpeg" or ".jpg", set to "image/jpeg"
  //      --> for ".png", set to "image/png"
  //      etc.
  //    You should support the file types mentioned above,
  //    as well as ".txt", ".js", ".css", ".xml", ".gif",
  //    and any other extensions to get bikeapalooza
  //    to match the solution server.
  //
  // be sure to set the response code, protocol, and message
  // in the HttpResponse as well.
  // STEP 2:
  // can move this to the top to avoid redundant code:
  ret.set_protocol("HTTP/1.1");
  // create a URLParser and parse the URI
  URLParser parser;
  parser.Parse(uri);
  // file_name will just be the path_
  string file_name = parser.path();
  // because this is a file request, we know the URI starts with
  // /static/, so we just gotta strip the first part
  file_name = file_name.substr(STATIC);
  // now use a FileReader to read the file into memory, we don't have
  // to worry about hcecking if the path is safe, because those are all
  // handled b the ReadFile()
  FileReader reader(base_dir, file_name);
  // declare a string to receive contents
  string contents;
  // attemp to read into contents
  if (!reader.ReadFile(&contents)) {
    // If you couldn't find the file, return an HTTP 404 error.
    ret.set_response_code(404);
    ret.set_message("Not Found");
    ret.AppendToBody("<html><body>Couldn't find file \""
                     + EscapeHtml(file_name)
                     + "\"</body></html>\n");
    return ret;
  }
  // success! set the right codes and copy contents into ret via
  // AppendToBody
  ret.set_response_code(200);
  ret.set_message("OK");
  ret.AppendToBody(contents);
  // now try to figure out the file type
  string extension("");
  // rfind returns the index of LAST occurence of a string
  size_t ext_index = file_name.rfind(".");
  if (ext_index != string::npos) {
    extension = file_name.substr(ext_index);
  }
  // now we can set the appropriate content-type header
  if (extension == ".html" || extension == ".htm") {
    ret.set_content_type("text/html");
  } else if (extension == ".jpeg" || extension == ".jpg") {
    ret.set_content_type("image/jpeg");
  } else if (extension == ".png") {
    ret.set_content_type("image/png");
  } else if (extension == ".txt") {
    ret.set_content_type("text/plain");
  } else if (extension == ".js") {
    ret.set_content_type("application/javascript");
  } else if (extension == ".css") {
    ret.set_content_type("text/css");
  } else if (extension == ".xml") {
    ret.set_content_type("text/xml");
  } else if (extension == ".gif") {
    ret.set_content_type("image/gif");
  // I looked up some additional common file extensions
  // and included them
  } else if (extension == ".json") {
    ret.set_content_type("application/json");
  } else if (extension == ".svg") {
    ret.set_content_type("image/svg+xml");
  } else if (extension == ".pdf") {
    ret.set_content_type("application/pdf");
  } else {
    // default from online
    ret.set_content_type("application/octet-stream");
  }
  // now all fields have been set and we can return ret
  return ret;
}

static HttpResponse ProcessQueryRequest(const string &uri,
                                        const list<string> &indices,
                                        const string &base_dir) {
  // The response we're building up.
  HttpResponse ret;

  // Your job here is to figure out how to present the user with
  // the same query interface as our solution_binaries/http333d server.
  // A couple of notes:
  //
  // 1. The 333gle logo and search box/button should be present on the site.
  //
  // 2. If the user had previously typed in a search query, you also need
  //    to display the search results.
  //
  // 3. you'll want to use the URLParser to parse the uri and extract
  //    search terms from a typed-in search query.  convert them
  //    to lower case.
  //
  // 4. Initialize and use hw3::QueryProcessor to process queries with the
  //    search indices.
  //
  // 5. With your results, try figuring out how to hyperlink results to file
  //    contents, like in solution_binaries/http333d. (Hint: Look into HTML
  //    tags!)

  // STEP 3:
  // set protocol and codes
  ret.set_protocol("HTTP/1.1");
  ret.set_response_code(200);
  ret.set_message("OK");
  ret.set_content_type("text/html");
  // start with the image and search box
  ret.AppendToBody(kThreegleStr);
  // parse URI to get search terms
  URLParser parser;
  parser.Parse(uri);
  // get the "terms" from parser's args_ map
  string terms(parser.args()["terms"]);
  // if there are no search terms present then
  // return empty page with search interface (already set in ret)
  if (terms.empty()) {
    ret.AppendToBody("</body></html>\n");
    return ret;
  }
  // convert the terms to lowercase and split into words by " " delimiter
  boost::to_lower(terms);
  vector<string> query;
  // keep token compress on in case of double space by user
  boost::split(query, terms, boost::is_any_of(" "), boost::token_compress_on);
  // somehow if the query is empty after all that checking, just return ret
  if (query.empty()) {
    ret.AppendToBody("</body></html>\n");
    return ret;
  }
  // construct QueryProcessor using passed in indices
  hw3::QueryProcessor qp(indices);
  // create an output vector of QueryResults from ProcessQuery
  vector<hw3::QueryProcessor::QueryResult> results = qp.ProcessQuery(query);
  // now display the results
  if (results.empty()) {
    // nothing matched the query
    ret.AppendToBody("<p><br>\n");
    ret.AppendToBody("No results found for <b>");
    ret.AppendToBody(EscapeHtml(terms));
    ret.AppendToBody("</b>\n");
    ret.AppendToBody("</p>\n");
  } else {
    // we have a match, time to display the results
    ret.AppendToBody("<p><br>\n");
    ret.AppendToBody(std::to_string(results.size()));
    ret.AppendToBody(" results found for <b>");
    ret.AppendToBody(EscapeHtml(terms));
    ret.AppendToBody("</b>\n");
    ret.AppendToBody("</p>\n");
    // now we can display the actual results as hyperlinks in an
    // unordered list
    ret.AppendToBody("<ul>\n");
    for (const auto &result : results) {
      // make a hyper link
      ret.AppendToBody("<li><a href=\"/static/");
      // document name
      ret.AppendToBody(result.document_name);
      ret.AppendToBody("\">");
      // display the document name
      ret.AppendToBody(EscapeHtml(result.document_name));
      // end link
      ret.AppendToBody("</a> [");
      // display rank in brackets
      ret.AppendToBody(std::to_string(result.rank));
      // wrap up list item
      ret.AppendToBody("]</li>\n");
    }
    // finish off the unordered list
    ret.AppendToBody("</ul>\n");
  }
  ret.AppendToBody("</body></html>\n");
  return ret;
}

static bool StringStartsWith(const string &s, const string &prefix) {
  return s.substr(0, prefix.size()) == prefix;
}


}  // namespace hw4
