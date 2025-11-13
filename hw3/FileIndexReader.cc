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

#include "./FileIndexReader.h"

#include <string>

#include <sys/types.h>  // for stat()
#include <sys/stat.h>   // for stat()
#include <unistd.h>     // for stat()

extern "C" {
  #include "libhw1/CSE333.h"
}
#include "./Utils.h"  // for class CRC32.
// The above include also gives us kMagicNum


using std::string;

namespace hw3 {

FileIndexReader::FileIndexReader(const string &file_name,
                                 bool validate) {
  // Stash a copy of the index file's name.
  file_name_ = file_name;

  // Open a (FILE*) associated with filename.  Crash on error.
  file_ = fopen(file_name_.c_str(), "rb");
  Verify333(file_ != nullptr);

  // STEP 1.
  // Make the (FILE*) be unbuffered by the C standard library; see
  // "man setbuf" for more info.  Note that there may still be buffers
  // implemented by the POSIX libraries, the operating system, or even
  // in the hardware itself.
  // man setbuf() states applications should use setvbuf() in order
  // to detect errors so we use that format
  // make sure it returns 0
  Verify333(setvbuf(file_, NULL, _IONBF, 0) == 0);

  // STEP 2.
  // Read the entire file header and convert to host format.
  // first declare an IndexFileHeader
  IndexFileHeader header;
  // would make this a Verify333 statement but we need to close
  // the file stream if it fails so we just do Verify333(false)
  // at the end to close
  if (fread(&header, sizeof(IndexFileHeader), 1, file_) != 1) {
    fclose(file_);
    Verify333(false);
  }
  // convert to host format
  header.ToHostFormat();
  // then set header_ = header for the below Verify333's
  // or else it will just comapre to a size of 0 or null
  header_ = header;

  // STEP 3.
  // Verify that the magic number is correct.  Crash if not.
  Verify333(header.magic_number == kMagicNumber);

  // Make sure the index file's length lines up with the header fields.
  struct stat f_stat;
  Verify333(stat(file_name_.c_str(), &f_stat) == 0);
  Verify333(
    f_stat.st_size == static_cast<unsigned>(
      sizeof(IndexFileHeader) + header_.doctable_bytes + header_.index_bytes));

  if (validate) {
    // Re-calculate the checksum, make sure it matches that in the header.
    // Use fread() and pass the bytes you read into the crcobj.
    // Note you don't need to do any host/network order conversion,
    // since we're doing this byte-by-byte.
    CRC32 crc_obj;
    static constexpr int kBufSize = 512;
    uint8_t buf[kBufSize];
    int left_to_read = header_.doctable_bytes + header_.index_bytes;
    while (left_to_read > 0) {
      // STEP 4.
      // You should only need to modify code inside the while loop for
      // this step. Remember that file_ is now unbuffered, so care needs
      // to be put into how the file is sequentially read
      // see if we should read kBufSize bytes, or less if we are near the end
      int bytes_to_read;
      if (left_to_read < kBufSize) {
        bytes_to_read = left_to_read;
      } else {
        bytes_to_read = kBufSize;
      }
      // if the fread != bytes_to_read, then close the file and crash
      if (fread(buf, 1, bytes_to_read, file_) !=
          static_cast<size_t>(bytes_to_read)) {
        fclose(file_);
        Verify333(false);
      }
      // now fold each byte into CRC
      for (int i = 0; i < bytes_to_read; i++) {
        crc_obj.FoldByteIntoCRC(buf[i]);
      }
      left_to_read -= bytes_to_read;
    }
    Verify333(crc_obj.GetFinalCRC() == header_.checksum);
  }
  // Everything looks good; we're done!
}

FileIndexReader::~FileIndexReader() {
  // Close the (FILE*).
  Verify333(fclose(file_) == 0);
}

DocTableReader* FileIndexReader::NewDocTableReader() const {
  // The docid->name mapping starts at offset sizeof(IndexFileHeader) in
  // the index file.  Be sure to dup the (FILE*) rather than sharing
  // it across objects, just so that we don't end up with the possibility
  // of threads contending for the (FILE*) and associated with race
  // conditions.
  FILE *fdup = FileDup(file_);
  IndexFileOffset_t file_offset = sizeof(IndexFileHeader);
  return new DocTableReader(fdup, file_offset);
}

IndexTableReader* FileIndexReader::NewIndexTableReader() const {
  // The index (word-->docid table) mapping starts at offset
  // (sizeof(IndexFileHeader) + doctable_size_) in the index file.  Be
  // sure to dup the (FILE*) rather than sharing it across objects,
  // just so that we don't end up with the possibility of threads
  // contending for the (FILE*) and associated race conditions.
  return new IndexTableReader(FileDup(file_),
                              sizeof(IndexFileHeader) + header_.doctable_bytes);
}

}  // namespace hw3
