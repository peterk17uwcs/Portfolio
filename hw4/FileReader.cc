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

#include <stdio.h>
#include <string>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <memory>  // std::unique_ptr<>

extern "C" {
  #include "libhw2/FileParser.h"
}

#include "./HttpUtils.h"
#include "./FileReader.h"

using std::string;

namespace hw4 {

bool FileReader::ReadFile(string *const contents) {
  string full_file = basedir_ + "/" + fname_;

  // Read the file into memory, and store the file contents in the
  // output parameter "contents."  Be careful to handle binary data
  // correctly; i.e., you probably want to use the two-argument
  // constructor to std::string (the one that includes a length as a
  // second argument).
  //
  // You might find ::ReadFileToString() from HW2 useful here. Remember that
  // this function uses malloc to allocate memory, so you'll need to use
  // free() to free up that memory after copying to the string output
  // parameter.
  //
  // Alternatively, you can use a unique_ptr with a malloc/free
  // deleter to automatically manage this for you; see the comment in
  // HttpUtils.h above the MallocDeleter class for details.

  // STEP 1:
  // create a size field for ReadFileToString()
  int size;
  // exists outside of parent directory
  // I came back to add this just in case, and it seems to help
  // protect against the directory traversal attack so I'm stoked!
  if (IsPathSafe(basedir_, full_file) == false) {
    return false;
  }
  // copy the contents of full_file to file_contents, and record the size
  std::unique_ptr<char, MallocDeleter<char>> file_contents(
    ReadFileToString(full_file.c_str(), &size));
  // read failed, return false
  if (file_contents == nullptr) {
    return false;
  }
  // use the two arg constructor to omit the '\0'
  // pass the contents back through *contents
  // NEED to use .get() to return a raw pointer
  *contents = string(file_contents.get(), size);
  // unique_ptr handles memory dynamically allocated!
  // and return true!
  return true;
}

}  // namespace hw4
