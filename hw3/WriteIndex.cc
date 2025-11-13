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

#include "./WriteIndex.h"

#include <cstdio>    // for (FILE *).
#include <cstring>   // for strlen(), etc.

// We need to peek inside the implementation of a HashTable so
// that we can iterate through its buckets and their chain elements.
extern "C" {
  #include "libhw1/CSE333.h"
  #include "libhw1/HashTable_priv.h"
}
#include "./LayoutStructs.h"
#include "./Utils.h"

namespace hw3 {
//////////////////////////////////////////////////////////////////////////////
// Helper function declarations and constants.

static constexpr int kFailedWrite = -1;

// Helper function to write the docid->filename mapping from the
// DocTable "dt" into file "f", starting at byte offset "offset".
// Returns the size of the written DocTable or a negative value on error.
static int WriteDocTable(FILE *f, DocTable *dt, IndexFileOffset_t offset);

// Helper function to write the MemIndex "mi" into file "f", starting
// at byte offset "offset".  Returns the size of the written MemIndex
// or a negative value on error.
static int WriteMemIndex(FILE *f, MemIndex *mi, IndexFileOffset_t offset);

// Helper function to write the index file's header into file "f".
// Will atomically write the kMagicNumber as its very last operation;
// as a result, if we crash part way through writing an index file,
// it won't contain a valid kMagicNumber and the rest of HW3 will
// know to report an error.  On success, returns the number of header
// bytes written; on failure, a negative value.
static int WriteHeader(FILE *f, int doctable_bytes, int memidx_bytes);

// Function pointer used by WriteHashTable() to write a HashTable's
// HTKeyValue_t element into the index file at a specified byte offset.
//
// Arguments:
//   - f: the file to write into.
//   - offset: the byte offset into "f", at which we should
//             write the element.
//   - kv: a pointer to the key value pair to be interpreted and written.
//
// Returns:
//   - the number of bytes written, or a negative value on error.
typedef int (*WriteElementFn)(FILE *f, IndexFileOffset_t offset,
                              HTKeyValue_t* kv);

// Writes a HashTable into the index file at a specified byte offset.
//
// Writes a header (BucketListHeader), a list of bucket records (BucketRecord),
// then the bucket contents themselves (using a content-specific instance of
// WriteElementFn).
//
// Since this function can write any HashTable, regardless of its contents,
// it is the core functionality of the file.
//
// Arguments:
//   - f: the file to write into.
//   - offset: the byte offset into "f", at which we should write the
//             hashtable.
//   - ht: the hashtable to write.
//   - fn: a function that serializes a single HTKeyValue_t.  Needs to be
//         specific to the hashtable's contents.
//
// Returns:
//   - the number of bytes written, or a negative value on error.
static int WriteHashTable(FILE *f, IndexFileOffset_t offset, HashTable *ht,
                          WriteElementFn fn);

// Helper function used by WriteHashTable() to write a BucketRecord (ie, a
// "bucket_rec" within the hw3 diagrams).
//
// Arguments:
//   - f: the file to write into.
//   - offset: the byte offset into "f", at which we should
//             write the BucketRecord.
//   - numElts: the number of elements in the bucket.  Used to initialize
//              the BucketRecord's contents.
//   - bucketOffset: the offset at which the bucket (not the BucketRecord) is
//                   located in "f".
//
// Returns:
//   - the number of bytes written, or a negative value on error.
static int WriteHTBucketRecord(FILE *f, IndexFileOffset_t offset,
                               int32_t num_elts,
                               IndexFileOffset_t bucket_offset);

// Helper function used by WriteHashTable() to write out a bucket.
//
// Remember that a bucket consists of a LinkedList of elements.  Thus, this
// function writes out a list of ElementPositionRecords, describing the
// location (as a byte offset) of each element, followed by a series of
// elements thesmelves (serialized using an element-specific WriteElementFn).
//
// Arguments:
//   - f: the file to write into.
//   - offset: the byte offset into "f", at which we should write the bucket.
//   - li: the bucket's contents.
//   - fn: a function that serializes a single HTKeyValue_t -- stored as
//         the list's LLPayload_t -- within the LinkedList.
//
// Returns:
//   - the number of bytes written, or a negative value on error.
static int WriteHTBucket(FILE *f, IndexFileOffset_t offset,
                         LinkedList *li, WriteElementFn fn);


//////////////////////////////////////////////////////////////////////////////
// "Writer" functions
//
// Functions that comply with the WriteElementFn signature, to be used when
// writing hashtable elements to disk.

// Writes an element of the IdToName table from a DocTable into
// a specified file at a specified offset.
static int WriteDocidToDocnameFn(FILE *f, IndexFileOffset_t offset,
                                 HTKeyValue_t *kv);


// Writes an element of the MemIndex into a
// a specified file at a specified offset.
static int WriteWordToPostingsFn(FILE *f, IndexFileOffset_t offset,
                                 HTKeyValue_t *kv);

// Writes an element of an inner postings table into
// a specified file at a specified offset.
static int WriteDocIDToPositionListFn(FILE *f, IndexFileOffset_t offset,
                                      HTKeyValue_t *kv);


//////////////////////////////////////////////////////////////////////////////
// WriteIndex

int WriteIndex(MemIndex *mi, DocTable *dt, const char *file_name) {
  // Do some sanity checking on the arguments we were given.
  Verify333(mi != nullptr);
  Verify333(dt != nullptr);
  Verify333(file_name != nullptr);

  // fopen() the file for writing; use mode "wb+" to indicate binary,
  // write mode, and to create/truncate the file.
  FILE *f = fopen(file_name, "wb+");
  if (f == nullptr) {
    return kFailedWrite;
  }

  // Remember that the format of the index file is a header, followed by a
  // doctable, and then lastly a memindex.
  //
  // We write out the doctable and memindex first, since we need to know
  // their sizes before we can calculate the header.  So we'll skip over
  // the header for now.
  IndexFileOffset_t cur_pos = sizeof(IndexFileHeader);

  // Write the document table.
  int dt_bytes = WriteDocTable(f, dt, cur_pos);
  if (dt_bytes == kFailedWrite) {
    fclose(f);
    unlink(file_name);  // delete the file
    return kFailedWrite;
  }
  cur_pos += dt_bytes;

  // STEP 1.
  // Write the memindex.
  // use our helper function for writing the memIndex
  int mi_bytes = WriteMemIndex(f, mi, cur_pos);
  // check that the returned number of bytes doesn't equal -1
  // if it does, then close the file, delete it, and return the -1 value
  if (mi_bytes == kFailedWrite) {
    fclose(f);
    unlink(file_name);
    return kFailedWrite;
  }
  // we won't increment the cur_pos because we're going to
  // decrement it later anyways

  // STEP 2.
  // Finally, backtrack to write the index header and write it.
  cur_pos -= dt_bytes;
  cur_pos -= sizeof(IndexFileHeader);
  // Now we are at the start of the IndexFile, and are able to write
  // the header
  int h_bytes = WriteHeader(f, dt_bytes, mi_bytes);
  // if the write fails, clsoe the file stream, delete file and return -1
  if (h_bytes == kFailedWrite) {
    fclose(f);
    unlink(file_name);
    return kFailedWrite;
  }
  // for returning the total number of bytes written as cur_pos should = 0
  cur_pos += h_bytes;
  cur_pos += dt_bytes;
  cur_pos += mi_bytes;
  // Clean up and return the total amount written.
  fclose(f);
  return cur_pos;
}


//////////////////////////////////////////////////////////////////////////////
// Helper function definitions

static int WriteDocTable(FILE *f, DocTable *dt, IndexFileOffset_t offset) {
  // Break the DocTable abstraction in order to grab the docid->filename
  // hash table, then serialize it to disk.
  return WriteHashTable(f, offset, DT_GetIDToNameTable(dt),
                        &WriteDocidToDocnameFn);
}

static int WriteMemIndex(FILE *f, MemIndex *mi, IndexFileOffset_t offset) {
  // Use WriteHashTable() to write the MemIndex into the file.  You'll
  // need to pass in the WriteWordToPostingsFn helper function as the
  // final argument.
  return WriteHashTable(f, offset, mi, &WriteWordToPostingsFn);
}

static int WriteHeader(FILE *f, int doctable_bytes, int memidx_bytes) {
  // STEP 3.
  // We need to calculate the checksum over the doctable and index
  // table.  (Note that the checksum does not include the index file
  // header, just these two tables.)
  //
  // Use fseek() to seek to the right location, and use a CRC32 object
  // to do the CRC checksum calculation, feeding it characters that you
  // read from the index file using fread().
  // Seek to the start of the doctable.
  CRC32 crc;
  // first seek forward 16 bytes (IndexFileHeader struct size)
  fseek(f, sizeof(IndexFileHeader), SEEK_SET);
  // declare an usigned char to read ASCII
  unsigned char byte;
  // use fread one byte at a time, will return a value != 1 when EOF is reached
  while (fread(&byte, 1, 1, f) == 1) {
    crc.FoldByteIntoCRC(byte);
  }

  // Write the header fields.  Be sure to convert the fields to
  // network order before writing them!
  IndexFileHeader header(kMagicNumber, crc.GetFinalCRC(),
                         doctable_bytes, memidx_bytes);
  header.ToDiskFormat();

  if (fseek(f, 0, SEEK_SET) != 0) {
    return kFailedWrite;
  }
  if (fwrite(&header, sizeof(IndexFileHeader), 1, f) != 1) {
    return kFailedWrite;
  }

  // Use fsync to flush the header field to disk.
  Verify333(fsync(fileno(f)) == 0);

  // We're done!  Return the number of header bytes written.
  return sizeof(IndexFileHeader);
}


static int WriteHashTable(FILE *f, IndexFileOffset_t offset, HashTable *ht,
                          WriteElementFn fn) {
  // Write the HashTable's header, which consists simply of the number of
  // buckets.
  BucketListHeader header(ht->num_buckets);
  header.ToDiskFormat();
  if (fseek(f, offset, SEEK_SET) != 0) {
    return kFailedWrite;
  }
  if (fwrite(&header, sizeof(BucketListHeader), 1, f) != 1) {
    return kFailedWrite;
  }

  // The byte offset of the next BucketRecord we want to write.  Remember that
  // the bucket records are located after the bucket header.
  IndexFileOffset_t record_pos = offset + sizeof(BucketListHeader);

  // The byte offset of the next bucket we want to write.  Reember that
  // the buckets are placed after the bucket header and the entire list
  // of BucketRecords.
  IndexFileOffset_t bucket_pos = offset + sizeof(BucketListHeader)
    + (ht->num_buckets) * sizeof(BucketRecord);

  // Iterate through the hashtable contents, first writing each bucket record
  // (ie, the BucketRecord) and then jumping forward in the file to write
  // the bucket contents itself.
  //
  // Be sure to handle the corner case where the bucket's chain is
  // empty.  For that case, you still have to write a record for the
  // bucket, but you won't write a bucket.
  for (int i = 0; i < ht->num_buckets; i++) {
    // STEP 4.
    // define variables for the chain_len and the size of the bucket for the BR
    int32_t chain_len;
    int bucket_size;
    LinkedList* chain = ht->buckets[i];
    LLIterator* chain_iter = LLIterator_Allocate(chain);
    chain_len = LinkedList_NumElements(chain);
    int br_write = WriteHTBucketRecord(f, record_pos, chain_len, bucket_pos);
    // if for whatever reason we don't write the BucketRecord correctly
    // then return -1
    if (br_write != sizeof(BucketRecord)) {
      return kFailedWrite;
    }
    // increment the record_pos
    record_pos += sizeof(BucketRecord);
    // if the chain_len is 0 then we end execution here
    if (chain_len == 0) {
      // free to avoid memory leakage, and continue to avoid rest of loop
      LLIterator_Free(chain_iter);
      continue;
    }
    // there are elements in the chain, assume normal execution
    // Write the HT Bucket, we will be using the fn passed, since this
    // mgiht be writing the docTable hashtable, or some other table,
    // and we want this to be as general as possible
    bucket_size = WriteHTBucket(f, bucket_pos, chain, fn);
    if (bucket_size == kFailedWrite) {
      return kFailedWrite;
    }
    // increment the bucket_pos
    bucket_pos += bucket_size;
    // to avoid memory leaks!
    LLIterator_Free(chain_iter);
  }

  // Calculate and return the total number of bytes written.
  return bucket_pos - offset;
}

static int WriteHTBucketRecord(FILE *f,
                               IndexFileOffset_t offset,
                               int32_t num_elts,
                               IndexFileOffset_t bucket_offset) {
  // STEP 5.
  // Initialize a BucketRecord in network byte order.
  BucketRecord br(num_elts, bucket_offset);
  // convert to network byte order
  br.ToDiskFormat();

  // fseek() to where we want to write this record.
  if (fseek(f, offset, SEEK_SET) != 0) {
    return kFailedWrite;
  }

  // STEP 6.
  // Write the BucketRecord.
  // write the BucketRecord data into the file, if not
  // successful return -1
  if (fwrite(&br, sizeof(BucketRecord), 1, f) != 1) {
    return kFailedWrite;
  }

  // Calculate and return how many bytes we wrote.
  return sizeof(BucketRecord);
}

static int WriteHTBucket(FILE *f, IndexFileOffset_t offset, LinkedList *li,
                         WriteElementFn fn) {
  int num_elts = LinkedList_NumElements(li);
  if (num_elts == 0) {
    // Not an error; nothing to write
    return 0;
  }

  // The byte offset of the next ElementPositionRecord we want to write.
  IndexFileOffset_t record_pos = offset;

  // The byte offset of the next element we want to write.  Remember that
  // the elements are placed after the entire list of ElementPositionRecords.
  IndexFileOffset_t element_pos = offset
    + sizeof(ElementPositionRecord) * num_elts;

  // Iterate through the list contents, first writing each entry's (ie, each
  // payload's) ElementPositionRecord and then jumping forward in the file
  // to write the element itself.
  //
  // Be sure to write in network order, and use the "fn" argument to write
  // the element (ie, the list payload) itself.
  LLIterator *it = LLIterator_Allocate(li);
  Verify333(it != nullptr);
  for (int i = 0; i < num_elts; i++) {
    // STEP 7.
    // fseek() to the where the ElementPositionRecord should be written,
    // then fwrite() it in network order.
    // Construct ElementPositionRecord, then convert to network byte order
    ElementPositionRecord element_rec(element_pos);
    element_rec.ToDiskFormat();
    // fseek to where we want to write the EPR, return -1 if it doesn't work
    if (fseek(f, record_pos, SEEK_SET) != 0) {
      return kFailedWrite;
    }
    // then write, if it doesn't work return -1
    if (fwrite(&element_rec, sizeof(ElementPositionRecord), 1, f) != 1) {
      return kFailedWrite;
    }

    // STEP 8.
    // Write the element itself, using fn.
    // first get the element in the LinkedList (it will be an HTKV)
    LLPayload_t payload;
    LLIterator_Get(it, &payload);
    HTKeyValue_t* kv = reinterpret_cast<HTKeyValue_t*> (payload);
    // use the fn to write the kv in the style requested, pass the returned
    // int (bytes written) to element_size
    int element_size = fn(f, element_pos, kv);
    if (element_size == kFailedWrite) {
      return kFailedWrite;
    }
    // Advance to the next element in the chain, updating our offsets.
    record_pos += sizeof(ElementPositionRecord);
    // use the passed back element_size to update offset
    element_pos += element_size;
    LLIterator_Next(it);
  }
  LLIterator_Free(it);

  // Return the total amount of data written.
  return element_pos - offset;
}


//////////////////////////////////////////////////////////////////////////////
// "Writer" functions

// This write_element_fn is used to write a doc_id->doc_name mapping
// element, i.e., an element of the "doctable" table.
static int WriteDocidToDocnameFn(FILE *f, IndexFileOffset_t offset,
                                 HTKeyValue_t *kv) {
  // STEP 9.
  // Determine the file name length
  // We can use strlen(), but we have to cast the value
  // to a char* this will give us the num of bytes EXCLUDING NULL TERMINATOR
  // (since each ascii char is a byte)
  // we also need to store teh file_name for the fwrite
  // later so just declare it here
  // I am using a reinterpret_cast because I don't believe
  // that the HTValue_t is explicitly stored as a char*
  char* file_name = reinterpret_cast<char*> (kv->value);
  int16_t file_name_bytes = strlen(file_name);
  // I have a feeling there will be a hidden test
  // that deals with an extremely long file name,
  // still nice to have during debugging
  if (file_name_bytes < 0) {
    //std::cerr << "FILE NAME TOO LONG" << endl;
    return kFailedWrite;
  }

  // fwrite() the docid from "kv".  Remember to convert to
  // disk format before writing.
  DoctableElementHeader header(kv->key, file_name_bytes);
  header.ToDiskFormat();

  // fseek() to the provided offset and then write the header.
  if (fseek(f, offset, SEEK_SET) != 0) {
    return kFailedWrite;
  }
  // Then fwrite() the file_name, recall we don't need the null terminator
  if (fwrite(&header, sizeof(DoctableElementHeader), 1, f) != 1) {
    return kFailedWrite;
  }

  // STEP 10.
  // fwrite() the file name.  We don't write the null-terminator from the
  // string, just the characters, since we've already written a length
  // field for the string.
  // First fseek(), return -1 if doesn't work. Make sure to jump ahead
  // of the DocTableELementHeader we wrote earlier
  if (fseek(f, offset + sizeof(DoctableElementHeader), SEEK_SET) != 0) {
    return kFailedWrite;
  }
  // Then fwrite() the file_name, note that we are writing it without
  // the null terminator character
  // to silence the compiler warning
  size_t file_name_bytes_comp = static_cast<size_t>(file_name_bytes);
  if (fwrite(file_name, 1, file_name_bytes, f) != file_name_bytes_comp) {
    return kFailedWrite;
  }

  // STEP 11.
  // Calculate and return the total amount written.
  // If we made it this far we can assume all of the write operations
  // succeeded so we can just return this in an int
  int bytes_written = sizeof(DoctableElementHeader) + file_name_bytes;
  return bytes_written;
}

// This write_element_fn is used to write a DocID + position list
// element (i.e., an element of a nested docID table) into the file at
// offset 'offset'.
static int WriteDocIDToPositionListFn(FILE *f,
                                      IndexFileOffset_t offset,
                                      HTKeyValue_t *kv) {
  // Extract the docID from the HTKeyValue_t.  We can use static_cast<>
  // safely here, because these are both typedefs of uint64_t
  DocID_t doc_id = static_cast<DocID_t>(kv->key);

  // Extract the positions LinkedList from the HTKeyValue_t and determine its
  // size.  We must use reinterpret_cast<> here, because we are casting to/from
  // unrelated pointer types; see Google's C++ style guide.
  LinkedList *positions = reinterpret_cast<LinkedList*>(kv->value);
  int num_positions = LinkedList_NumElements(positions);

  // STEP 12.
  // Write the header, in disk format.
  // You'll need to fseek() to the right location in the file.
  // Writing a DocIDElementHeader, convert it to network byte order
  DocIDElementHeader header(doc_id, num_positions);
  header.ToDiskFormat();
  // now seek and return -1 if doesn't work
  if (fseek(f, offset, SEEK_SET) != 0) {
    return kFailedWrite;
  }
  // now write the header to disk, and return -1 if unsuccessful
  if (fwrite(&header, sizeof(DocIDElementHeader), 1, f) != 1) {
    return kFailedWrite;
  }
  // Loop through the positions list, writing each position out.
  DocIDElementPosition position;
  LLIterator *it = LLIterator_Allocate(positions);
  Verify333(it != nullptr);
  int pos_offset = offset + sizeof(DocIDElementHeader);
  for (int i = 0; i < num_positions; i++) {
    // STEP 13.
    // Get the next position from the list.
    LLPayload_t payload;
    LLIterator_Get(it, &payload);

    // STEP 14.
    // Truncate to 32 bits, then convert it to network order and write it out.
    // extract integer from payload and assign it to
    // DocIDElementPosition.position
    position.position = static_cast<DocPositionOffset_t>(
      reinterpret_cast<uintptr_t>(payload));
    // then convert to network byte order
    position.ToDiskFormat();

    // seek to the correct position
    if (fseek(f, pos_offset, SEEK_SET) != 0) {
      return kFailedWrite;
    }
    // write to where we seeked, return -1 if unsuccessful
    if (fwrite(&position, sizeof(DocPositionOffset_t), 1, f) != 1) {
      return kFailedWrite;
    }
    // increment the position offset for next, if this is the last
    // element then we will use the starting point of the next byte
    // to return the number of bytes written
    pos_offset += sizeof(DocIDElementPosition);
    // Advance to the next position.
    LLIterator_Next(it);
  }
  LLIterator_Free(it);

  // STEP 15.
  // Calculate and return the total amount of data written.
  // pos_offset is sizeof(DocIDElementHeader) + i*(num_positions)
  // OR the total amount of bytes we wrote if we subtract the initial
  // offset from it
  return pos_offset-offset;
}

// This write_element_fn is used to write a WordPostings
// element into the file at position 'offset'.
static int WriteWordToPostingsFn(FILE *f,
                                 IndexFileOffset_t offset,
                                 HTKeyValue_t *kv) {
  // Extract the WordPostings from the HTKeyValue_t.  Recall that we must use
  // reinterpret_cast<> when casting to/from unrelated pointer types; see
  // Google's C++ style guide.
  WordPostings *wp = reinterpret_cast<WordPostings*>(kv->value);
  Verify333(wp != nullptr);

  // STEP 16.
  // Prepare the wordlen field.
  char* word = wp->word;
  int16_t word_bytes = strlen(word);

  // Write the nested DocID->positions hashtable (i.e., the "docID
  // table" element in the diagrams).  Use WriteHashTable() to do it,
  // passing it the wp->postings table and using the
  // WriteDocIDToPositionListFn helper function as the final parameter.
  int ht_bytes = WriteHashTable(
    f,
    offset + sizeof(WordPostingsHeader) + word_bytes,
    wp->postings,
    &WriteDocIDToPositionListFn);

  if (ht_bytes == kFailedWrite) {
    return kFailedWrite;
  }

  // STEP 17.
  // Write the header, in network order, in the right place in the file.
  WordPostingsHeader header(word_bytes, ht_bytes);
  header.ToDiskFormat();
  // header just goes at offset as its the first part of the WordPostings
  if (fseek(f, offset, SEEK_SET) != 0) {
    return kFailedWrite;
  }
  // then write to where you seeked, returning -1 if it doesn't work
  if (fwrite(&header, sizeof(WordPostingsHeader), 1, f) != 1) {
    return kFailedWrite;
  }

  // STEP 18.
  // Write the word itself, excluding the null terminator, in the right
  // place in the file.
  // first seek to after the header
  if (fseek(f, offset + sizeof(WordPostingsHeader), SEEK_SET) != 0) {
    return kFailedWrite;
  }
  // so the compiler stays quiet
  size_t word_bytes_comp = static_cast<size_t> (word_bytes);
  if (fwrite(word, 1, word_bytes, f) != word_bytes_comp) {
    return kFailedWrite;
  }
  // STEP 19.
  // Calculate and return the total amount of data written.
  int bytes_written = ht_bytes + sizeof(WordPostingsHeader) + word_bytes;
  return bytes_written;
}
}  // namespace hw3
