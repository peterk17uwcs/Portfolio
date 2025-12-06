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

#include <dirent.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <signal.h>
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <list>

#include "./ServerSocket.h"
#include "./HttpServer.h"

using std::cerr;
using std::cout;
using std::endl;
using std::list;
using std::string;

// Print out program usage, and exit() with EXIT_FAILURE.
static void Usage(char *prog_name);

// Parse command-line arguments to get port, path, and indices to use
// for your http333d server.
//
// Params:
// - argc: number of argumnets
// - argv: array of arguments
// - port: output parameter returning the port number to listen on
// - path: output parameter returning the directory with our static files
// - indices: output parameter returning the list of index file names
//
// Calls Usage() on failure. Possible errors include:
// - path is not a readable directory
// - index file names are readable
static void GetPortAndPath(int argc,
                           char **argv,
                           uint16_t *const port,
                           string *const path,
                           list<string> *const indices);

int main(int argc, char **argv) {
  // Print out welcome message.
  cout << "Welcome to http333d, the UW CSE333 web server!" << endl;
  cout << "  Copyright 2012 Steven Gribble" << endl;
  cout << "  http://www.cs.washington.edu/homes/gribble" << endl;
  cout << endl;
  cout << "initializing:" << endl;
  cout << "  parsing port number and static files directory..." << endl;

  // Ignore the SIGPIPE signal, otherwise we'll crash out if a client
  // disconnects unexpectedly.
  signal(SIGPIPE, SIG_IGN);

  // Get the port number and list of index files.
  uint16_t port_num;
  string static_dir;
  list<string> indices;
  GetPortAndPath(argc, argv, &port_num, &static_dir, &indices);
  cout << "    port: " << port_num << endl;
  cout << "    static file path: " << static_dir << endl;

  // Run the server.
  hw4::HttpServer hs(port_num, static_dir, indices);
  if (!hs.Run()) {
    cerr << "  server failed to run!?" << endl;
  }

  cout << "server completed!  Exiting." << endl;
  return EXIT_SUCCESS;
}


static void Usage(char *prog_name) {
  cerr << "Usage: " << prog_name << " port staticfiles_directory indices+";
  cerr << endl;
  exit(EXIT_FAILURE);
}

static void GetPortAndPath(int argc,
                           char **argv,
                           uint16_t *const port,
                           string *const path,
                           list<string> *const indices) {
  // Here are some considerations when implementing this function:
  // - There is a reasonable number of command line arguments
  // - The port number is reasonable
  // - The path (i.e., argv[2]) is a readable directory
  // - You have at least 1 index, and all indices are readable files

  // STEP 1:
  // need at least 4 args, ./http333d, portnum, dir, indices
  if (argc < 4) {
    // obviously if this file is called argv[0] will be the prog name
    Usage(argv[0]);
  }
  // grab port num
  int port_num = atoi(argv[1]);
  // if less than 1 or greater than 65535, obviously bad port num
  // give the user usage
  if (port_num < 1 || port_num > 65535) {
    cerr << "Invalid port number: " << argv[1] << endl;
    Usage(argv[0]);
  }
  // pass it back through port param
  // we obviously know that it was a valid int as it got past the above
  // check so we can static_cast it
  *port = static_cast<uint16_t>(port_num);
  // check that the path is directory we can reach and read
  struct stat dir_stat;
  // if stat doesn't return 0 we can't find it, print out error message
  // and print usage
  if (stat(argv[2], &dir_stat) != 0) {
    cerr << "Could not find directory: " << argv[2] << endl;
    Usage(argv[0]);
  }
  // check if it really is a directory
  if (!S_ISDIR(dir_stat.st_mode)) {
    cerr << "Not a directory: " << argv[2] << endl;
    Usage(argv[0]);
  }
  // okay it is valid, create a string for the dir path
  // and pass it through path
  *path = string(argv[2]);
  // check that all indices are valid
  for (int i = 3; i < argc; i++) {
    // create a file stat
    struct stat file_stat;
    // if stat() returns non 0, can't find it, print error message and usage
    if (stat(argv[i], &file_stat) != 0) {
      cerr << "Could not find index file: " << argv[i] << endl;
      Usage(argv[0]);
    }
    // if it isn't a regular (expected file) print error and usage
    if (!S_ISREG(file_stat.st_mode)) {
      cerr << "Not a regular file: " << argv[i] << endl;
      Usage(argv[0]);
    }
    // valid, push the file into indices
    indices->push_back(string(argv[i]));
  }
}

