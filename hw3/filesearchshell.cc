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

#include <algorithm>  // for transform
#include <cstdlib>    // for EXIT_SUCCESS, EXIT_FAILURE
#include <iostream>   // for std::cout, std::cerr, etc.
#include <list>       // for list of index files
#include <sstream>    // for parsing words
#include <string>     // for words
#include <vector>     // for the return from processing queries

#include "./QueryProcessor.h"

using std::cerr;
using std::endl;
using std::string;
using std::vector;
using hw3::QueryProcessor;
using std::cout;
using std::cin;
using std::list;
using std::stringstream;
using std::transform;


// Error usage message for the client to see
// Arguments:
// - prog_name: Name of the program
static void Usage(char *prog_name);

// Your job is to implement the entire filesearchshell.cc
// functionality. We're essentially giving you a blank screen to work
// with; you need to figure out an appropriate design, to decompose
// the problem into multiple functions or classes if that will help,
// to pick good interfaces to those functions/classes, and to make
// sure that you don't leak any memory.
//
// Here are the requirements for a working solution:
//
// The user must be able to run the program using a command like:
//
//   ./filesearchshell ./foo.idx ./bar/baz.idx /tmp/blah.idx [etc]
//
// i.e., to pass a set of filenames of indices as command line
// arguments. Then, your program needs to implement a loop where
// each loop iteration it:
//
//  (a) prints to the console a prompt telling the user to input the
//      next query.
//
//  (b) reads a white-space separated list of query words from
//      std::cin, converts them to lowercase, and constructs
//      a vector of c++ strings out of them.
//
//  (c) uses QueryProcessor.cc/.h's QueryProcessor class to
//      process the query against the indices and get back a set of
//      query results.  Note that you should instantiate a single
//      QueryProcessor  object for the lifetime of the program, rather
//      than  instantiating a new one for every query.
//
//  (d) print the query results to std::cout in the format shown in
//      the transcript on the hw3 web page.
//
// Also, you're required to quit out of the loop when std::cin
// experiences EOF, which a user passes by pressing "control-D"
// on the console.  As well, users should be able to type in an
// arbitrarily long query -- you shouldn't assume anything about
// a maximum line length.  Finally, when you break out of the
// loop and quit the program, you need to make sure you deallocate
// all dynamically allocated memory.  We will be running valgrind
// on your filesearchshell implementation to verify there are no
// leaks or errors.
//
// You might find the following technique useful, but you aren't
// required to use it if you have a different way of getting the
// job done.  To split a std::string into a vector of words, you
// can use a std::stringstream to get the job done and the ">>"
// operator. See, for example, "gnomed"'s post on stackoverflow for
// their example on how to do this:
//
//   http://stackoverflow.com/questions/236129/c-how-to-split-a-string
//
// (Search for "gnomed" on that page. They use an istringstream, but
// a stringstream gets the job done too.)
//
// Good luck, and write beautiful code!

// helper method for parsing the query into individual words
// converting them to lower case, and then returning them
// in a vector of strings
// Args - query: user inputted query
static void ParseTransform(string query, vector<string> *const query_words);

// helper method for printing our results
// Args - result: a vector of QueryResults from processing the query
// the user put in
static void printResult(vector<QueryProcessor::QueryResult>);

int main(int argc, char **argv) {
  if (argc < 2) {
    Usage(argv[0]);
  }
  // STEP 1:
  // Implement filesearchshell!
  // Probably want to write some helper methods ...
  // create the list of index files from the command line
  list<string> index_files;
  // take the index file names and push them into the list
  for (int i = 1; i < argc; i++) {
    index_files.push_back(argv[i]);
  }
  // Create the single QueryProcessor object that will run as long
  // as our program is running
  QueryProcessor qp(index_files);
  while (1) {
    // print out the prompt for a query
    cout << "Enter query:" << endl;
    // create string for query
    string line;
    if (!getline(cin, line)) {
      // then we break because EOF (ctrl+D) is reached
      break;
    }
    // we have a string representing the query, now create a
    // vector of strings to break our query down
    vector<string> query_words;
    ParseTransform(line, &query_words);
    // skip the query if it is empty
    if (query_words.empty()) {
      continue;
    }
    // NOW create a vector of QueryResults using the ProcessQuery()
    // method we so helpfully defined
    vector<QueryProcessor::QueryResult> result = qp.ProcessQuery(query_words);
    // then print the QueryResults
    printResult(result);
    // onto the next query!
  }
  // user ctrl+D'd out of the service, return EXIT_SUCCESS
  return EXIT_SUCCESS;
}

static void Usage(char *prog_name) {
  cerr << "Usage: " << prog_name << " [index files+]" << endl;
  exit(EXIT_FAILURE);
}

static void ParseTransform(string query, vector<string> *const query_words) {
  // create a string stream object to parse the query
  stringstream ss(query);
  string word;
  // iterate through each word in the query
  while (ss >> word) {
    // converts to lower case
    transform(word.begin(), word.end(), word.begin(), ::tolower);
    query_words->push_back(word);
  }
  // all done!
}

static void printResult(vector<QueryProcessor::QueryResult> result) {
  // if the result is empty then we print [no result]
  // to match the transcript
  if (result.empty()) {
    cout << "  [no results]" << endl;
  } else {
    for (const auto &doc : result) {
      // print out two spaces, the file name, (# occurences)
      // for each doc in the vector<QueryResult>
      cout << "  " << doc.document_name << " ("
           << doc.rank << ")" << endl;
    }
    // all done!
  }
}

