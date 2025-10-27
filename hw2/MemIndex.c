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

#include "./MemIndex.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "libhw1/CSE333.h"
#include "libhw1/HashTable.h"
#include "libhw1/LinkedList.h"


///////////////////////////////////////////////////////////////////////////////
// Constants and declarations of internal-only helpers
///////////////////////////////////////////////////////////////////////////////

// Happily, HashTables dynamically resize themselves, so we can start by
// allocating a small hashtable.
#define HASHTABLE_INITIAL_NUM_BUCKETS 2


// The following functions use the MI_ prefix instead of the MemIndex_ prefix,
// to indicate that they should not be considered part of the MemIndex's
// public API.

// Comparator usable by LinkedList_Sort(), which implements an increasing
// order by rank over SearchResult's.  If the caller is interested in a
// decreasing sort order, they should invert the return value.
static int MI_SearchResultComparator(LLPayload_t e1, LLPayload_t e2) {
  SearchResult *sr1 = (SearchResult*) e1;
  SearchResult *sr2 = (SearchResult*) e2;

  if (sr1->rank > sr2->rank) {
    return 1;
  } else if (sr1->rank < sr2->rank) {
    return -1;
  } else {
    return 0;
  }
}

// Deallocator usable by LinkedList_Free(), which frees a list of
// of DocPositionOffset_t.  Since these offsets are stored inline (ie, not
// malloc'ed), there is nothing to do in this function.
static void MI_NoOpFree(LLPayload_t ptr) { }

// Deallocator usable by HashTable_Free(), which frees a LinkedList of
// DocPositionOffset_t (ie, our posting list).  We use these LinkedLists
// in our WordPostings.
static void MI_PostingsFree(HTValue_t ptr) {
  LinkedList *list = (LinkedList*) ptr;
  LinkedList_Free(list, &MI_NoOpFree);
}

// Deallocator used by HashTable_Free(), which frees a WordPostings.  A
// MemIndex consists of a HashTable of WordPostings (ie, this is the top-level
// structure).
static void MI_ValueFree(HTValue_t ptr) {
  WordPostings *wp = (WordPostings*) ptr;

  free(wp->word);
  HashTable_Free(wp->postings, &MI_PostingsFree);

  free(wp);
}

///////////////////////////////////////////////////////////////////////////////
// MemIndex implementation
///////////////////////////////////////////////////////////////////////////////
MemIndex* MemIndex_Allocate(void) {
  HashTable *index = HashTable_Allocate(HASHTABLE_INITIAL_NUM_BUCKETS);
  Verify333(index != NULL);
  return index;
}

void MemIndex_Free(MemIndex *index) {
  HashTable_Free(index, &MI_ValueFree);
}

int MemIndex_NumWords(MemIndex *index) {
  return HashTable_NumElements(index);
}

void MemIndex_AddPostingList(MemIndex *index, char *word, DocID_t doc_id,
                             LinkedList *postings) {
  HTKey_t key = FNVHash64((unsigned char*) word, strlen(word));
  HTKeyValue_t mi_kv, postings_kv, unused;
  WordPostings *wp;

  // STEP 1.
  // Remove this early return.  We added this in here so that your unittests
  // would pass even if you haven't finished your MemIndex implementation.
  // First, we have to see if the passed-in word already exists in
  // the inverted index.
  if (!HashTable_Find(index, key, &mi_kv)) {
    // STEP 2.
    // No, this is the first time the inverted index has seen this word.  We
    // need to prepare and insert a new WordPostings structure.  After
    // malloc'ing it, we need to:
    //   (1) find existing memory or allocate new memory for the WordPostings'
    //       word field (hint: remember that this function takes ownership
    //       of the passed-in word).
    //   (2) allocate a new hashtable for the WordPostings' docID->postings
    //       mapping.
    //   (3) insert the the new WordPostings into the inverted index (ie, into
    //       the "index" table).
    // malloc memeory and verify not NULL, assign word field and postings field
    wp = (WordPostings*) malloc(sizeof(WordPostings));
    Verify333(wp != NULL);
    wp->word = word;
    // allocate a new hashtable for postings (which is doc_id->LL)
    wp->postings = HashTable_Allocate(HASHTABLE_INITIAL_NUM_BUCKETS);
    Verify333(wp->postings != NULL);
    // this key value pair should be the hash of the word -> wordPostings
    // after that insert it into the index table
    mi_kv.key = key;
    mi_kv.value = wp;
    HashTable_Insert(index, mi_kv, &unused);
  } else {
    // Yes, this word already exists in the inverted index.  There's no need
    // to insert it again.

    // Instead of allocating a new WordPostings, we'll use the one that's
    // already in the inverted index.
    wp = (WordPostings*) mi_kv.value;

    // Ensure we don't have hash collisions (two different words that hash to
    // the same key, which is very unlikely).
    Verify333(strcmp(wp->word, word) == 0);

    // Now we can free the word (since the caller gave us ownership of it).
    free(word);
  }

  // At this point, we have a WordPostings struct which represents the posting
  // list for this word.  Add this new document's postings to it.

  // Verify that this document is not already in the posting list.
  Verify333(!HashTable_Find(wp->postings, doc_id, &postings_kv));

  // STEP 3.
  // Insert a new entry into the wp->postings hash table.
  // The entry's key is this docID and the entry's value
  // is the "postings" (ie, word positions list) we were passed
  // as an argument.
  // assign the fields, then insert postings_kv into wp->postings,
  // and pass &unused to get the old kv (there wont be one)
  postings_kv.key = doc_id;
  postings_kv.value = postings;
  HashTable_Insert(wp->postings, postings_kv, &unused);
}

LinkedList* MemIndex_Search(MemIndex *index, char *query[], int query_len) {
  LinkedList *ret_list;
  HTKeyValue_t kv;
  WordPostings *wp;
  HTKey_t key;
  int i;

  // If the user provided us with an empty search query, return NULL
  // to indicate failure.
  if (query_len == 0) {
    return NULL;
  }

  // STEP 4.
  // The most interesting part of Part C starts here...!
  //
  // Look up the first query word (ie, query[0]) in the inverted index.  For
  // each document that matches, allocate and initialize a SearchResult
  // structure (the initial computed rank is the number of times the word
  // appears in that document).  Finally, append the SearchResult onto ret_list
  // first obtain the key hash so we can search effectively
  key = FNVHash64((unsigned char*) query[0], strlen(query[0]));
  if (!HashTable_Find(index, key, &kv)) {
    // we couldn't find the first query word, for now we will return NULL
    return NULL;
  }
  // since query[0] was found, the kv.value will hold the wordPosting
  wp = (WordPostings*) kv.value;
  // allocate the ret_list and verify not NULL
  ret_list = LinkedList_Allocate();
  Verify333(ret_list != NULL);
  // allocate an iterator to go through the WordPostings->Postings
  // table and verify not NULL
  HTIterator* wp_it = HTIterator_Allocate(wp->postings);
  Verify333(wp_it != NULL);
  while (HTIterator_IsValid(wp_it)) {
    // get the doc and indexes LL kv pair store it in wp_kv
    HTKeyValue_t wp_kv;
    HTIterator_Get(wp_it, &wp_kv);
    // obtain the doc_id and the list of indexes, and then
    // get te number of occurences in that doc
    DocID_t doc_id = wp_kv.key;
    LinkedList* indexes = (LinkedList*) wp_kv.value;
    int appearances = LinkedList_NumElements(indexes);
    // NOW we can create a SearchResult, malloc it so it persists
    // verify its not NULL, assign the doc_id and set the initial
    // rank value to be the number of occurences
    SearchResult* sr = (SearchResult*) malloc(sizeof(SearchResult));
    Verify333(sr != NULL);
    sr->doc_id = doc_id;
    sr->rank = appearances;
    // now we can append it to the ret_list
    LinkedList_Append(ret_list, sr);
    // and then move on to the next kv
    HTIterator_Next(wp_it);
  }
  // free our iterator we allocated earlier
  HTIterator_Free(wp_it);
  // Great; we have our search results for the first query
  // word.  If there is only one query word, we're done!
  // Sort the result list and return it to the caller.
  if (query_len == 1) {
    LinkedList_Sort(ret_list, false, &MI_SearchResultComparator);
    return ret_list;
  }
  // OK, there are additional query words.  Handle them one
  // at a time.
  for (i = 1; i < query_len; i++) {
    LLIterator *ll_it;
    int j, num_docs;
    // STEP 5.
    // Look up the next query word (query[i]) in the inverted index.
    // If there are no matches, it means the overall query
    // should return no documents, so free ret_list and return NULL.
    // find the string hash for query[i]
    key = FNVHash64((unsigned char*) query[i], strlen(query[i]));
    if (!HashTable_Find(index, key, &kv)) {
      // there are no docs that contain the THIS word in the query
      // specifically so we will return NULL (after freeing teh ret_list)
      LinkedList_Free(ret_list, (LLPayloadFreeFnPtr)free);
      return NULL;
    }
    // STEP 6.
    // There are matches.  We're going to iterate through
    // the docIDs in our current search result list, testing each
    // to see whether it is also in the set of matches for
    // the query[i].
    //
    // If it is, we leave it in the search
    // result list and we update its rank by adding in the
    // number of matches for the current word.
    //
    // If it isn't, we delete that docID from the search result list.
    ll_it = LLIterator_Allocate(ret_list);
    Verify333(ll_it != NULL);
    num_docs = LinkedList_NumElements(ret_list);
    // first we need the wp struct and postings table
    wp = (WordPostings*) kv.value;
    HashTable* wp_table = wp->postings;
    for (j = 0; j < num_docs; j++) {
      // Make a new SearchResult* so we can manipulate the one in ret_list
      SearchResult* sr;
      LLIterator_Get(ll_it, (LLPayload_t*)&sr);
      // make a new HTKeyValue_t to not get our other ones confused with it
      // we will also use this to add to and remove docs
      HTKeyValue_t wp_kv;
      if (HashTable_Find(wp_table, sr->doc_id, &wp_kv)) {
        // this means we found the docID of the sr* in the postings table
        // of docs->LL for our query[i], take the number of elements and
        // add it to the rank of the SearchResult
        LinkedList* positions = (LinkedList*) wp_kv.value;
        // increment the value at sr->rank
        int appearances = LinkedList_NumElements(positions);
        sr->rank += appearances;
        // now advance to the next element
        LLIterator_Next(ll_it);
      } else {
        // the searchResult->doc_id wasn't found in our wordpostings
        // table for query[i], so we must remove this searchResult
        LLIterator_Remove(ll_it, (LLPayloadFreeFnPtr)free);
      }
      // if for whatever reason we empty the searchResult ret_list
      // before the j counter is done I've included this, but this
      // should be highly unlikely, anyways just frees our malloced
      // LLIter, and frees the return list, and then returns NULL
      if (LinkedList_NumElements(ret_list) == 0) {
        LLIterator_Free(ll_it);
        LinkedList_Free(ret_list, (LLPayloadFreeFnPtr)free);
        return NULL;
      }
    }
    LLIterator_Free(ll_it);

    // We've finished processing this current query word.  If there are no
    // documents left in our result list, free ret_list and return NULL.
    if (LinkedList_NumElements(ret_list) == 0) {
      LinkedList_Free(ret_list, (LLPayloadFreeFnPtr)free);
      return NULL;
    }
  }

  // Sort the result list by rank and return it to the caller.
  LinkedList_Sort(ret_list, false, &MI_SearchResultComparator);
  return ret_list;
}
