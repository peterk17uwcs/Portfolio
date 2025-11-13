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

#include "./QueryProcessor.h"

#include <iostream>
#include <algorithm>
#include <list>
#include <string>
#include <vector>
// need for my implementation of tracking
// if every word in the query was matched
#include <map>

extern "C" {
  #include "./libhw1/CSE333.h"
}

using std::list;
using std::sort;
using std::string;
using std::vector;
using std::map;

namespace hw3 {

QueryProcessor::QueryProcessor(const list<string> &index_list, bool validate) {
  // Stash away a copy of the index list.
  index_list_ = index_list;
  array_len_ = index_list_.size();
  Verify333(array_len_ > 0);

  // Create the arrays of DocTableReader*'s. and IndexTableReader*'s.
  dtr_array_ = new DocTableReader*[array_len_];
  itr_array_ = new IndexTableReader*[array_len_];

  // Populate the arrays with heap-allocated DocTableReader and
  // IndexTableReader object instances.
  list<string>::const_iterator idx_iterator = index_list_.begin();
  for (int i = 0; i < array_len_; i++) {
    FileIndexReader fir(*idx_iterator, validate);
    dtr_array_[i] = fir.NewDocTableReader();
    itr_array_[i] = fir.NewIndexTableReader();
    idx_iterator++;
  }
}

QueryProcessor::~QueryProcessor() {
  // Delete the heap-allocated DocTableReader and IndexTableReader
  // object instances.
  Verify333(dtr_array_ != nullptr);
  Verify333(itr_array_ != nullptr);
  for (int i = 0; i < array_len_; i++) {
    delete dtr_array_[i];
    delete itr_array_[i];
  }

  // Delete the arrays of DocTableReader*'s and IndexTableReader*'s.
  delete[] dtr_array_;
  delete[] itr_array_;
  dtr_array_ = nullptr;
  itr_array_ = nullptr;
}

// This structure is used to store a index-file-specific query result.
typedef struct {
  DocID_t doc_id;  // The document ID within the index file.
  int rank;        // The rank of the result so far.
} IdxQueryResult;

vector<QueryProcessor::QueryResult>
QueryProcessor::ProcessQuery(const vector<string> &query) const {
  Verify333(query.size() > 0);

  // STEP 1.
  // (the only step in this file)
  vector<QueryProcessor::QueryResult> final_result;
  // iterate thorugh every index file
  for (int i = 0; i < array_len_; i++) {
    // vector to keep track of DocID's and their occurences for words
    // in the query in this index, through ourr handy IdxQueryResult struct
    vector<IdxQueryResult> doc_occurences;
    // my old implementation was returning any doc that matched a word in the
    // query, so we will keep track of the number of words in the query that
    // it matches, and if it matches every single word, then we will add it
    // to the return list
    map<DocID_t, int> doc_query_word_count;
    // now process each word in the query
    // we will do this for each index file (obviosuly)
    for (const string &word : query) {
      // itr_array[i] contains a IndexTableReader* for IndexFile i
      // we can use the LookUpWord() method of a IndexTableReader that
      // returns a DocIDTableReader*, the LookUpWord() method
      // returns the DocIDTableReader* with all of the docs that contain
      // this word, which we will use to find the number of occurences
      // of each word and then append to the map from earlier
      DocIDTableReader* doc_id_tr = itr_array_[i]->LookupWord(word);
      if (doc_id_tr == nullptr) {
        // this means there was no DocID containing
        // the word in this index, so we continue to the
        // next word, as per the spec if no docs match
        // the query then we return an empty vector
        continue;
      }
      // create a list of the all the DocIDElementHeader's that contain
      // this word in this index file, the nice thing about these
      // headers is they contain the DocID and the number of occurences
      // of THIS WORD (because we are in the nested docTable in index)
      list<DocIDElementHeader> docid_list = doc_id_tr->GetDocIDList();
      for (const DocIDElementHeader &header : docid_list) {
        // for each DocID that matches our criteria so far, add
        // its number of occurences of this word to our vector
        // of IdxQueryResults by incrementing its rank
        // or creating a new entry (if teh doc_id hasnt come up yet)
        // define a found flag
        bool found = false;
        for (auto &result : doc_occurences) {
          if (result.doc_id == header.doc_id) {
            // if the doc_id already exists in here
            // then incrememnt it
            result.rank += header.num_positions;
            // set our flag to true
            found = true;
            // and break this for loop and do the next docID
            break;
          }
        }
        if (!found) {
          // after the loop above has executed, if the found
          // flag is still false then we have to add a new record
          IdxQueryResult new_doc;
          new_doc.doc_id = header.doc_id;
          new_doc.rank = header.num_positions;
          doc_occurences.push_back(new_doc);
        }
        // regardless we increment the count of this doc_id as it
        // matched this query word
        doc_query_word_count[header.doc_id] += 1;
      }
      // clean up the DocIDTableReader for this word (because
      // it is heap allocated from LookUpWord() method call)
      delete doc_id_tr;
    }

    // now we have processed every word in the query (for this index file)
    // so we will do some clean up and convert the DocID's to file names
    // before we look at the next index file (the doc_id's may differ)
    for (const IdxQueryResult &entry : doc_occurences) {
      // Make sure the doc contained every single word in the query
      if (doc_query_word_count[entry.doc_id] ==
          static_cast<int>(query.size())) {
        // now we find the document name with our VERY HANDY dtr_array
        // this contains the DocTableReader's (NOT DocIDTableReader's)
        // for each index file, we can use this for it's very handy
        // LookUpDocID() method that returns the string name (through
        // the parameter) for the DocID passed in
        string doc_name;
        Verify333(dtr_array_[i]->LookupDocID(entry.doc_id, &doc_name));
        // the method returns true if it is contained,
        // which it should be in here, I can't imagine a
        // case where it would fail, but we will keep it
        // as a Verify333 statement so we can debug if necessary
        // rather than have a silent bug
        QueryResult result;
        // assign the fields to the QueryResult
        result.document_name = doc_name;
        result.rank = entry.rank;
        final_result.push_back(result);
      }
    }
    // now done for this index file, can go on to the next one
  }

  // Sort the final results.
  sort(final_result.begin(), final_result.end());
  return final_result;
}

}  // namespace hw3
