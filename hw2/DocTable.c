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
#include "./DocTable.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libhw1/CSE333.h"
#include "libhw1/HashTable.h"

#define HASHTABLE_INITIAL_NUM_BUCKETS 2
// Feature test macro enabling strdup (c.f., Linux Programming Interface p. 63)
#define _XOPEN_SOURCE 600


// This structure represents a DocTable; it contains two hash tables, one
// mapping from document id to document name, and one mapping from
// document name to document id.
struct doctable_st {
  HashTable *id_to_name;  // mapping document id to document name
  HashTable *name_to_id;  // mapping document name to document id
  DocID_t    max_id;      // max doc ID allocated so far
};

DocTable* DocTable_Allocate(void) {
  DocTable *dt = (DocTable*) malloc(sizeof(DocTable));
  Verify333(dt != NULL);

  dt->id_to_name = HashTable_Allocate(HASHTABLE_INITIAL_NUM_BUCKETS);
  dt->name_to_id = HashTable_Allocate(HASHTABLE_INITIAL_NUM_BUCKETS);
  dt->max_id = 1;  // we reserve max_id = 0 for the invalid docID

  return dt;
}

void DocTable_Free(DocTable *table) {
  Verify333(table != NULL);

  // STEP 1.
  /*HTKeyValue_t oldkv;
  HTIterator* iter = HTIterator_Allocate(table->name_to_id);
  while (HTIterator_IsValid(iter)) {
    Verify333(HTIterator_Get(iter, &oldkv));
    // cast it to a char* because it our free function can free that
    free((char*)oldkv.value);
    if (!HTIterator_Next(iter)) {
      break;
    }
  }
  // free the iterator we malloced earlier, free the HashTables, and
  // finally free the actual struct
  HTIterator_Free(iter);*/
  HashTable_Free(table->id_to_name, &free);
  HashTable_Free(table->name_to_id, &free);
  free(table);
}

int DocTable_NumDocs(DocTable *table) {
  Verify333(table != NULL);
  return HashTable_NumElements(table->id_to_name);
}

DocID_t DocTable_Add(DocTable* table, char* doc_name) {
  char *doc_copy;
  DocID_t *doc_id;
  DocID_t res;
  HTKeyValue_t kv, old_kv;

  Verify333(table != NULL);

  // STEP 2.
  // Check to see if the document already exists.  Then make a copy of the
  // doc_name and allocate space for the new ID.
  HTKey_t hash_key = FNVHash64((unsigned char*) doc_name, strlen(doc_name));
  if (HashTable_Find(table->name_to_id, hash_key, &old_kv)) {
    // because the document already exists just return
    // the DocID_t associated with it, first cast
    // the kv.value ptr to a DocID_t*, then dereference the value
    res = *((DocID_t*)old_kv.value);
    return res;
  }
  // malloc space for the doc_name_copy, and then copy it over
  doc_copy = malloc(strlen(doc_name) + 1);
  Verify333(doc_copy != NULL);
  strcpy(doc_copy, doc_name);
  // malloc space for the doc_id, tehn verify its not null
  doc_id = (DocID_t*) malloc(sizeof(DocID_t));
  Verify333(doc_id != NULL);
  *doc_id = table->max_id;
  table->max_id++;

  // STEP 3.
  // Set up the key/value for the id->name mapping, and do the insert.
  HTKeyValue_t id_to_name_kv;
  // cast the doc_id and doc_name to their appropriate types
  id_to_name_kv.key = (HTKey_t) *doc_id;
  id_to_name_kv.value = doc_copy;
  HashTable_Insert(table->id_to_name, id_to_name_kv, &old_kv);

  // STEP 4.
  // Set up the key/value for the name->id, and/ do the insert.
  // Be careful about how you calculate the key for this mapping.
  // You want to be sure that how you do this is consistent with
  // the provided code.
  HTKeyValue_t name_to_id_kv;
  // cast the doc_name and doc_id to their appropriate types
  // assuming the hash_key is implemented fine earlier, it
  // was used to find if the doc even existed so it should
  // work here
  name_to_id_kv.key = hash_key;
  name_to_id_kv.value = doc_id;
  HashTable_Insert(table->name_to_id, name_to_id_kv, &kv);
  return *doc_id;
}

DocID_t DocTable_GetDocID(DocTable *table, char *doc_name) {
  HTKey_t key;
  HTKeyValue_t kv;
  DocID_t res;

  Verify333(table != NULL);
  Verify333(doc_name != NULL);

  // STEP 5.
  // Try to find the passed-in doc in name_to_id table.
  // create a ptr to the table to make life easier
  HashTable* ht = table->name_to_id;
  // find the associated hashkey for the name
  key = FNVHash64((unsigned char*) doc_name, strlen(doc_name));
  if (HashTable_Find(ht, key, &kv)) {
    // perfect it has been found, can cast the kv.value ptr
    // to a DocID_t* and then dereference and return it
    res = *((DocID_t*)kv.value);
    return res;
  } else {
    // else we just have to return an invalid DocID
    return INVALID_DOCID;  // you may need to change this return value
  }
}

char* DocTable_GetDocName(DocTable *table, DocID_t doc_id) {
  HTKeyValue_t kv;

  Verify333(table != NULL);
  Verify333(doc_id != INVALID_DOCID);

  // STEP 6.
  // Lookup the doc_id in the id_to_name table,
  // and either return the string (i.e., the (char *)
  // saved in the value field for that key) or
  // NULL if the key isn't in the table.
  HashTable* ht = table->id_to_name;
  HTKey_t key = doc_id;
  char* res;
  if (HashTable_Find(ht, key, &kv)) {
    res = ((char*) kv.value);
    return res;
  } else {
    return NULL;  // you may need to change this return value
  }
}

HashTable* DT_GetIDToNameTable(DocTable *table) {
  Verify333(table != NULL);
  return table->id_to_name;
}

HashTable* DT_GetNameToIDTable(DocTable *table) {
  Verify333(table != NULL);
  return table->name_to_id;
}
