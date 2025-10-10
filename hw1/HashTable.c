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
#include <stdlib.h>
#include <stdint.h>

#include "CSE333.h"
#include "HashTable.h"
#include "LinkedList.h"
#include "HashTable_priv.h"

///////////////////////////////////////////////////////////////////////////////
// Internal helper functions.
//
#define INVALID_IDX -1

// Grows the hashtable (ie, increase the number of buckets) if its load
// factor has become too high.
static void MaybeResize(HashTable *ht);

int HashKeyToBucketNum(HashTable *ht, HTKey_t key) {
  return key % ht->num_buckets;
}

// Deallocation functions that do nothing.  Useful if we want to deallocate
// the structure (eg, the linked list) without deallocating its elements or
// if we know that the structure is empty.
static void LLNoOpFree(LLPayload_t freeme) { }
static void HTNoOpFree(HTValue_t freeme) { }


///////////////////////////////////////////////////////////////////////////////
// HashTable implementation.

// I am going to declare the find function here, so I can use it later,
// HashTable_Find takes in a ptr to a hashtable object, a key that you want
// to find, and a HTKeyValue_T* ptr that returns the key-value pair
// if the key is found in the table, returns true upon success, and false
// if the key isn't found
bool HashTable_Find(HashTable *table,
                    HTKey_t key,
                    HTKeyValue_t *keyvalue);

HTKey_t FNVHash64(unsigned char *buffer, int len) {
  // This code is adapted from code by Landon Curt Noll
  // and Bonelli Nicola:
  //     http://code.google.com/p/nicola-bonelli-repo/
  static const uint64_t FNV1_64_INIT = 0xcbf29ce484222325ULL;
  static const uint64_t FNV_64_PRIME = 0x100000001b3ULL;
  unsigned char *bp = (unsigned char *) buffer;
  unsigned char *be = bp + len;
  uint64_t hval = FNV1_64_INIT;

  // FNV-1a hash each octet of the buffer.
  while (bp < be) {
    // XOR the bottom with the current octet.
    hval ^= (uint64_t) * bp++;
    // Multiply by the 64 bit FNV magic prime mod 2^64.
    hval *= FNV_64_PRIME;
  }
  return hval;
}

HashTable* HashTable_Allocate(int num_buckets) {
  HashTable *ht;
  int i;

  Verify333(num_buckets > 0);

  // Allocate the hash table record.
  ht = (HashTable *) malloc(sizeof(HashTable));
  Verify333(ht != NULL);

  // Initialize the record.
  ht->num_buckets = num_buckets;
  ht->num_elements = 0;
  ht->buckets = (LinkedList **) malloc(num_buckets * sizeof(LinkedList *));
  Verify333(ht->buckets != NULL);
  for (i = 0; i < num_buckets; i++) {
    ht->buckets[i] = LinkedList_Allocate();
  }

  return ht;
}

void HashTable_Free(HashTable *table,
                    ValueFreeFnPtr value_free_function) {
  int i;

  Verify333(table != NULL);

  // Free each bucket's chain.
  for (i = 0; i < table->num_buckets; i++) {
    LinkedList *bucket = table->buckets[i];
    HTKeyValue_t *kv;

    // Pop elements off the chain list one at a time.  We can't do a single
    // call to LinkedList_Free since we need to use the passed-in
    // value_free_function -- which takes a HTValue_t, not an LLPayload_t -- to
    // free the caller's memory.
    while (LinkedList_NumElements(bucket) > 0) {
      Verify333(LinkedList_Pop(bucket, (LLPayload_t *)&kv));
      value_free_function(kv->value);
      free(kv);
    }
    // The chain is empty, so we can pass in the
    // null free function to LinkedList_Free.
    LinkedList_Free(bucket, LLNoOpFree);
  }

  // Free the bucket array within the table, then free the table record itself.
  free(table->buckets);
  free(table);
}

int HashTable_NumElements(HashTable *table) {
  Verify333(table != NULL);
  return table->num_elements;
}

// This was integral to the assignment, I defined a helper function
// that would mimic the function pointer from the LinkedList.c, so I
// could use the LLIterator_Remove function, it just takes in a void*
// and frees it, I tried making the param a HTKeyValue_t*, but the compiler
// doesn't like that so this is my solution
static void Free_KeyValue(void* keyvalue) {
  free(keyvalue);
}

// helper function I defined that returns the bucket number the
// key is in, ideally you will call this after calling HashTable_Find
// so you know it exists in there. Regardless, if some kind of remove
// operation is called in the middle of execution and you are doing parallel
// computing, then if it can't find the bucket containing the key then it
// returns INVALID_IDX, I might be overanalyzing but the fact that the table
// can resize scares me
static int HashTable_FindBucket(HashTable* table,
                         HTKey_t keyfind) {
  Verify333(table != NULL);
  int bucket = 0;
  for (int i = 0; i < table->num_buckets; i++) {
    LinkedList* ll = table->buckets[i];
    LLIterator* iter = LLIterator_Allocate(ll);
    HTKeyValue_t* kv;
    while (LLIterator_IsValid(iter)) {
      // this pattern of defining a payload is defined in the below methods,
      // but define a LLPayload_t, pass its address, cast it to a HTKeyValue_t*
      // compare the kv->key, finally when you find a match, pass it back to the
      // input ptr, and return the index
      LLPayload_t payload;
      LLIterator_Get(iter, &payload);
      kv = (HTKeyValue_t*) payload;
      if (keyfind == kv->key) {
        // forgot to include this last time, totally realized I wasn't
        // supposed to test the solution_bianries/test_suite
        LLIterator_Free(iter);
        bucket = i;
        return bucket;
      }
      LLIterator_Next(iter);
    }
    // forgot to include this, I just ctrl+F every LLIterator_Allocate(),
    // and found that I forgot to free after going to the next bucket, oops!
    LLIterator_Free(iter);
  }
  // not found despite being designed to be used after find
  // so jsut return an invalid index
  return INVALID_IDX;
}

bool HashTable_Insert(HashTable *table,
                      HTKeyValue_t newkeyvalue,
                      HTKeyValue_t *oldkeyvalue) {
  int bucket;
  LinkedList *chain;

  Verify333(table != NULL);
  MaybeResize(table);

  // Calculate which bucket and chain we're inserting into.
  bucket = HashKeyToBucketNum(table, newkeyvalue.key);
  chain = table->buckets[bucket];

  // STEP 1: finish the implementation of InsertHashTable.
  // This is a fairly complex task, so you might decide you want
  // to define/implement a helper function that helps you find
  // and optionally remove a key within a chain, rather than putting
  // all that logic inside here.  You might also find that your helper
  // can be reused in steps 2 and 3.
  // malloc a new KeyValue_t ptr because we need it in our HashTable to
  // persist between stackframes, then assign its value to the newkeyvalue
  HTKeyValue_t* newkeyvalueptr = malloc(sizeof(HTKeyValue_t));
  *newkeyvalueptr = newkeyvalue;
  // the case where the key isn't found in the table
  if (!HashTable_Find(table, newkeyvalue.key, oldkeyvalue)) {
    LinkedList_Push(chain, newkeyvalueptr);
    table->num_elements += 1;
    return false;
  } else {
    // the case where the key is found in the table
    // I know the hashFunction just mods by size so I don't have to worry
    // about the buckets being different upon resizing when I am inserting
    // values with the same key, but this logic did stump me for a while
    // until I realized I can just use the provided chain as the LL, no
    // need to reinvent the wheel with my find_bucket function when
    // keys are guaranteed to be the same
    // first define a LLIterator for the bucket we're inserting into
    LLIterator* iter = LLIterator_Allocate(chain);
    // this pattern is defined below in other methods, but I define a payload
    // object and then pass its address so its as close as possible to the
    // original LLIterator_Get method, then cast it to a HTKeyValue_t*
    // (known as kv), compare kv->key to the provided key for equality,
    // iterate to next key if isnt this element in the list
    HTKeyValue_t *kv;
    LLPayload_t payload;
    LLIterator_Get(iter, &payload);
    kv = (HTKeyValue_t*) payload;
    while (kv->key != newkeyvalue.key) {
      LLIterator_Next(iter);
      LLIterator_Get(iter, &payload);
      kv = (HTKeyValue_t*) payload;
    }
    // now we can pass it to the provided input param
    oldkeyvalue = kv;
    // then we can remove the original node using our defined helper
    // function that mimics the PayLoadFreeFunction
    LLIterator_Remove(iter, &Free_KeyValue);
    // we can now push it onto the LL
    LinkedList_Push(chain, newkeyvalueptr);
    // free the iterator we malloced earlier
    LLIterator_Free(iter);
    // DO NOT CHANGE THE NUM_ELEMENTS IN THIS CASE
    // and return true for success!
    return true;
  }
  // if you end up here, we will return false
  return false;
}

bool HashTable_Find(HashTable *table,
                    HTKey_t key,
                    HTKeyValue_t *keyvalue) {
  Verify333(table != NULL);

  // STEP 2: implement HashTable_Find.
  // iterate through the buckets, make a linked list
  // for each bucket, make an LLIterator for said LL
  // if the LL isn't null, check if the kv->key
  // == key,if so, set keyvalue to kv
  for (int i = 0; i < table->num_buckets; i++) {
    LinkedList* ll = table->buckets[i];
    LLIterator* iter = LLIterator_Allocate(ll);
    // define this for the below patter of extracting from
    // LLIterator_Get
    HTKeyValue_t *kv;
    while (LLIterator_IsValid(iter)) {
      // define a LLPayload_t variable, pass the address in
      // because it is supposed to be a pointer, convert it
      // to a HTKeyValue_t* stored in kv, if kv->key == key,
      // then we can pass the value through the ptr parameter
      // and return true
      LLPayload_t payload;
      LLIterator_Get(iter, &payload);
      kv = (HTKeyValue_t*) payload;
      if (key == kv->key) {
        *keyvalue = *kv;
        // forgot to free here:
        LLIterator_Free(iter);
        return true;
      }
      // this iterator->node->payload->key != key, so on to the
      // next node in the LL (If it exists)
      LLIterator_Next(iter);
    }
    // forgot to include this last time, totally realized I wasn't
    // supposed to test the solution_bianries/test_suite, must
    // free the iterator for this bucket
    LLIterator_Free(iter);
  }
  // the key isn't contained in the table so return false
  return false;
}

bool HashTable_Remove(HashTable *table,
                      HTKey_t key,
                      HTKeyValue_t *keyvalue) {
  Verify333(table != NULL);

  // STEP 3: implement HashTable_Remove.
  // Case where you find the key requested so you replace it
  // and return true. I rewrote a HashTable_FindBucket method,
  // which I honestly could've used as the if statement, but I wrote
  // it assuming that you ran HashTable_Find before and didn't want
  // to change the logic so I am going to leave my code inefficient
  if (HashTable_Find(table, key, keyvalue)) {
    // call FindBucket helper method
    int bucket = HashTable_FindBucket(table, key);
    // create a LL for the bucket found earlier
    LinkedList* chain = table->buckets[bucket];
    // Allocate an iterator, make sure to free this later
    LLIterator* iter = LLIterator_Allocate(chain);
    // alright the below pattern is a little confusing, I explain it below
    // in HTIterator_Get, but I create a payload object, pass its address so the
    // compilter thinks its a pointer, convert that into a HTKeyValue_t* object,
    // Then compare the kv key until it matches the provided key (IT WILL
    // BE IN THIS BUCKET BECAUSE OF THE EARLIER METHODS), then pass it
    // back through the return parameter
    LLPayload_t payload;
    LLIterator_Get(iter, &payload);
    HTKeyValue_t *kv = (HTKeyValue_t*) payload;
    while (kv->key != key) {
      LLIterator_Next(iter);
      LLIterator_Get(iter, &payload);
      kv = (HTKeyValue_t*) payload;
    }
    // this allows the data to be passed back through the passed parameter
    *keyvalue = *kv;
    // we then remove the object from the LL, I defined a helper function to
    // mimic the freeing ptr function from LinkedList.c
    LLIterator_Remove(iter, &Free_KeyValue);
    // obvioustly have to decrement the num elements if you remove something
    table->num_elements -= 1;
    // free the iterator we malloced earlier and return true
    LLIterator_Free(iter);
    return true;
  } else {
    // key wasn't found in table so return false
    return false;
  }
}


///////////////////////////////////////////////////////////////////////////////
// HTIterator implementation.

HTIterator* HTIterator_Allocate(HashTable *table) {
  HTIterator *iter;
  int         i;

  Verify333(table != NULL);

  iter = (HTIterator *) malloc(sizeof(HTIterator));
  Verify333(iter != NULL);

  // If the hash table is empty, the iterator is immediately invalid,
  // since it can't point to anything.
  if (table->num_elements == 0) {
    iter->ht = table;
    iter->bucket_it = NULL;
    iter->bucket_idx = INVALID_IDX;
    return iter;
  }

  // Initialize the iterator.  There is at least one element in the
  // table, so find the first element and point the iterator at it.
  iter->ht = table;
  for (i = 0; i < table->num_buckets; i++) {
    if (LinkedList_NumElements(table->buckets[i]) > 0) {
      iter->bucket_idx = i;
      break;
    }
  }
  Verify333(i < table->num_buckets);  // make sure we found it.
  iter->bucket_it = LLIterator_Allocate(table->buckets[iter->bucket_idx]);
  return iter;
}

void HTIterator_Free(HTIterator *iter) {
  Verify333(iter != NULL);
  if (iter->bucket_it != NULL) {
    LLIterator_Free(iter->bucket_it);
    iter->bucket_it = NULL;
  }
  free(iter);
}

bool HTIterator_IsValid(HTIterator *iter) {
  Verify333(iter != NULL);

  // STEP 4: implement HTIterator_IsValid.
  // Check to see if the bucket iterator isn't NULL, because we set it to
  // NULL in all other methods when it is invalid, if it is invalid then
  // obviously you should pass false
  if (iter->bucket_it != NULL) {
    return true;
  } else {
    return false;
  }
}

bool HTIterator_Next(HTIterator *iter) {
  Verify333(iter != NULL);

  // STEP 5: implement HTIterator_Next.
  Verify333(iter->bucket_it != NULL);
  // case where there is more in the list, super easy
  if (LLIterator_Next(iter->bucket_it)) {
    return true;
  }
  // Below we examine the case where the surrounding buckets might be empty,
  // but there may be more buckets further down with elements
  // I decided to free the Iterator here because we are going to the next LL
  LLIterator_Free(iter->bucket_it);
  // set the memory to NULL, if we can't find another element below then we pass
  // the NULL iterator
  iter->bucket_it = NULL;
  // incremenet the bucket index
  iter->bucket_idx++;
  // The case where there are more buckets because the index < num_buckets
  while (iter->bucket_idx < iter->ht->num_buckets) {
    // define a LL for the bucket
    LinkedList* ll = iter->ht->buckets[iter->bucket_idx];
    if (LinkedList_NumElements(ll) > 0) {
      // if there is an element in the LL, allocate a new iter, pass the
      // responsibility of freeing to the caller and return true because
      // we found another element
      iter->bucket_it = LLIterator_Allocate(ll);
      return true;
    }
    // keep iterating through the buckets because this one was empty
    iter->bucket_idx++;
  }
  // if you made it through the rest of the buckets then you should return false
  return false;
}

bool HTIterator_Get(HTIterator *iter, HTKeyValue_t *keyvalue) {
  Verify333(iter != NULL);

  // STEP 6: implement HTIterator_Get.
  // check to see if the iterator is NULL first
  if (iter->bucket_it == NULL) {
    return false;
  }
  // This part of the assignment took me the longest time and caused the most
  // issues, so I will take my time explaining it. Previously I was passing in
  // LLIterator_Get(iter->bucket_it, (LLPayload_t*) &keyvalue), while I thought
  // this would be fine, it turns out after many printf statements that this can
  // cause the bytes to be reinterpreted differently (I think). This error was
  // pretty hard to track because the HTIterator_Get() method is embedded within
  // a lot of other methods, and comes up as the other methods failing, so after
  // a lot of research I decided I can do the following code below, I refactored
  // a lot of my above code after finding this out, but using this helped me
  // pass everything
  if (LLIterator_IsValid(iter->bucket_it)) {
    // make just a LLPayload_t var, pass it in as an address, cast it to
    // HTKeyValue_t* and you have to make a new pointer for this, this was the
    // most confusing part, because if you just assign keyvalue=(HTKeyValue_T*)
    // payload, it doesn't make it outside of the scope of the function,
    // super weird semantics. Then assign *keyvalue = *kv, and then return true
    LLPayload_t payload;
    LLIterator_Get(iter->bucket_it, &payload);
    HTKeyValue_t* kv = (HTKeyValue_t*) payload;
    *keyvalue = *kv;
    return true;
  } else {
    // obviously if the iterator isn't valid you can't pass anything,
    // so return false
    return false;
  }
}

bool HTIterator_Remove(HTIterator *iter, HTKeyValue_t *keyvalue) {
  HTKeyValue_t kv;

  Verify333(iter != NULL);

  // Try to get what the iterator is pointing to.
  if (!HTIterator_Get(iter, &kv)) {
    return false;
  }

  // Advance the iterator.  Thanks to the above call to
  // HTIterator_Get, we know that this iterator is valid (though it
  // may not be valid after this call to HTIterator_Next).
  HTIterator_Next(iter);

  // Lastly, remove the element.  Again, we know this call will succeed
  // due to the successful HTIterator_Get above.
  Verify333(HashTable_Remove(iter->ht, kv.key, keyvalue));
  Verify333(kv.key == keyvalue->key);
  Verify333(kv.value == keyvalue->value);

  return true;
}

static void MaybeResize(HashTable *ht) {
  HashTable *newht;
  HashTable tmp;
  HTIterator *it;

  // Resize if the load factor is > 3.
  if (ht->num_elements < 3 * ht->num_buckets)
    return;

  // This is the resize case.  Allocate a new hashtable,
  // iterate over the old hashtable, do the surgery on
  // the old hashtable record and free up the new hashtable
  // record.
  newht = HashTable_Allocate(ht->num_buckets * 9);

  // Loop through the old ht copying its elements over into the new one.
  for (it = HTIterator_Allocate(ht);
       HTIterator_IsValid(it);
       HTIterator_Next(it)) {
    HTKeyValue_t item, unused;

    Verify333(HTIterator_Get(it, &item));
    HashTable_Insert(newht, item, &unused);
  }

  // Swap the new table onto the old, then free the old table (tricky!).  We
  // use the "no-op free" because we don't actually want to free the elements;
  // they're owned by the new table.
  tmp = *ht;
  *ht = *newht;
  *newht = tmp;

  // Done!  Clean up our iterator and temporary table.
  HTIterator_Free(it);
  HashTable_Free(newht, &HTNoOpFree);
}
