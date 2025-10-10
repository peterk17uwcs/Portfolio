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

#include "CSE333.h"
#include "LinkedList.h"
#include "LinkedList_priv.h"


///////////////////////////////////////////////////////////////////////////////
// LinkedList implementation.

LinkedList* LinkedList_Allocate(void) {
  // Allocate the linked list record.
  LinkedList *ll = (LinkedList *) malloc(sizeof(LinkedList));
  Verify333(ll != NULL);

  // STEP 1: initialize the newly allocated record structure.
  ll->num_elements = 0;
  ll->head = NULL;
  ll->tail = NULL;
  // Return our newly minted linked list.
  return ll;
}

void LinkedList_Free(LinkedList *list,
                     LLPayloadFreeFnPtr payload_free_function) {
  Verify333(list != NULL);
  Verify333(payload_free_function != NULL);

  // STEP 2: sweep through the list and free all of the nodes' payloads
  // (using the payload_free_function supplied as an argument) and
  // the nodes themselves.
  LinkedListNode* ln = list->head;
  // use a while loop to traverse the linked list
  while (ln != NULL) {
    payload_free_function(ln->payload);
    // last element, just free the node, and then set it to NULL
    // to end traversal
    if (ln->next == NULL) {
      free(ln);
      // some may call this unnecessary
      list->num_elements = 0;
      ln = NULL;
    } else {
      // move to the next node because it is safe, then free the prev node
      ln = ln->next;
      free(ln->prev);
      // kind of unecessary but might as well be consistent
      list->num_elements -= 1;
    }
  }
  // free the LinkedList
  free(list);
}

int LinkedList_NumElements(LinkedList *list) {
  Verify333(list != NULL);
  return list->num_elements;
}

void LinkedList_Push(LinkedList *list, LLPayload_t payload) {
  Verify333(list != NULL);

  // Allocate space for the new node.
  LinkedListNode *ln = (LinkedListNode *) malloc(sizeof(LinkedListNode));
  Verify333(ln != NULL);

  // Set the payload
  ln->payload = payload;

  if (list->num_elements == 0) {
    // Degenerate case; list is currently empty
    Verify333(list->head == NULL);
    Verify333(list->tail == NULL);
    ln->next = ln->prev = NULL;
    list->head = list->tail = ln;
    list->num_elements = 1;
  } else {
    // STEP 3: typical case; list has >=1 elements
    // set the prev of the new node to be NULL, set its next
    // to be the current head, then set the head to be the new node
    // and then increment the list size
    Verify333(list->head->prev == NULL);
    ln->prev = NULL;
    ln->next = list->head;
    list->head->prev = ln;
    list->head = ln;
    list->num_elements += 1;
  }
}

bool LinkedList_Pop(LinkedList *list, LLPayload_t *payload_ptr) {
  Verify333(payload_ptr != NULL);
  Verify333(list != NULL);

  // STEP 4: implement LinkedList_Pop.  Make sure you test for
  // and empty list and fail.  If the list is non-empty, there
  // are two cases to consider: (a) a list with a single element in it
  // and (b) the general case of a list with >=2 elements in it.
  // Be sure to call free() to deallocate the memory that was
  // previously allocated by LinkedList_Push().
  if (list->num_elements == 0) {
    Verify333(list->head == NULL);
    Verify333(list->tail == NULL);
    return false;
  }
  Verify333(list->head != NULL);
  Verify333(list->tail != NULL);
  // case where there is only one element
  if (list->num_elements == 1) {
    LinkedListNode* cur_node = list->head;
    // I HAD SO MUCH TROUBLE REALIZING WE NEEDED TO DO THIS
    *payload_ptr = list->head->payload;
    // set list head and tail to NULL, free the node, set size to 0
    free(cur_node);
    list->head = NULL;
    list->tail = NULL;
    list->num_elements = 0;
    return true;
  } else {
    // create a node that is the head of the list, set the new head
    // set the prev of the new head to be NULL
    Verify333(list->head != NULL);
    Verify333(list->tail != NULL);
    Verify333(list->head != list->tail);
    Verify333(list->head->prev == NULL);
    LinkedListNode* cur_node = list->head;
    *payload_ptr = list->head->payload;
    list->head = cur_node->next;
    free(cur_node);
    list->head->prev = NULL;
    list->num_elements -=1;
    return true;
  }
  // if you somehow manage to make it here, then you did something wrong,
  // regardless we should return false
  return false;
}

void LinkedList_Append(LinkedList *list, LLPayload_t payload) {
  Verify333(list != NULL);

  // STEP 5: implement LinkedList_Append.  It's kind of like
  // LinkedList_Push, but obviously you need to add to the end
  // instead of the beginning.

  // I am going to borrow the code from above
  // Allocate space for the new node.
  LinkedListNode *ln = (LinkedListNode *) malloc(sizeof(LinkedListNode));
  Verify333(ln != NULL);

  // Set the payload
  ln->payload = payload;

  if (list->num_elements == 0) {
    // Degenerate case; list is currently empty
    Verify333(list->head == NULL);
    Verify333(list->tail == NULL);
    ln->next = ln->prev = NULL;
    list->head = list->tail = ln;
    list->num_elements = 1;
  } else {
    // set the next ptr to NULL, fix the prev node's next to be ln,
    // set the ln's prev to be the tail, set the tail to ln, increment
    // the num of elements
    Verify333(list->head != NULL);
    Verify333(list->tail != NULL);
    ln->next = NULL;
    ln->prev = list->tail;
    list->tail->next = ln;
    list->tail = ln;
    list->num_elements += 1;
  }
}

void LinkedList_Sort(LinkedList *list, bool ascending,
                     LLPayloadComparatorFnPtr comparator_function) {
  Verify333(list != NULL);
  if (list->num_elements < 2) {
    // No sorting needed.
    return;
  }

  // We'll implement bubblesort! Nnice and easy, and nice and slow :)
  int swapped;
  do {
    LinkedListNode *curnode;

    swapped = 0;
    curnode = list->head;
    while (curnode->next != NULL) {
      int compare_result = comparator_function(curnode->payload,
                                               curnode->next->payload);
      if (ascending) {
        compare_result *= -1;
      }
      if (compare_result < 0) {
        // Bubble-swap the payloads.
        LLPayload_t tmp;
        tmp = curnode->payload;
        curnode->payload = curnode->next->payload;
        curnode->next->payload = tmp;
        swapped = 1;
      }
      curnode = curnode->next;
    }
  } while (swapped);
}


///////////////////////////////////////////////////////////////////////////////
// LLIterator implementation.

LLIterator* LLIterator_Allocate(LinkedList *list) {
  Verify333(list != NULL);

  // OK, let's manufacture an iterator.
  LLIterator *li = (LLIterator *) malloc(sizeof(LLIterator));
  Verify333(li != NULL);

  // Set up the iterator.
  li->list = list;
  li->node = list->head;

  return li;
}

void LLIterator_Free(LLIterator *iter) {
  Verify333(iter != NULL);
  free(iter);
}

bool LLIterator_IsValid(LLIterator *iter) {
  Verify333(iter != NULL);
  Verify333(iter->list != NULL);

  return (iter->node != NULL);
}

bool LLIterator_Next(LLIterator *iter) {
  Verify333(iter != NULL);
  Verify333(iter->list != NULL);
  Verify333(iter->node != NULL);

  // STEP 6: try to advance iterator to the next node and return true if
  // you succeed, false otherwise
  // Note that if the iterator is already at the last node,
  // you should move the iterator past the end of the list

  if (iter->node->next != NULL) {
    iter->node = iter->node->next;
    return true;
  } else {
    // going to move the iterator past the end of the list
    iter->node = NULL;
    return false;
  }
  // if you somehow end up here, we will return false
  return false;
}

void LLIterator_Get(LLIterator *iter, LLPayload_t *payload) {
  Verify333(iter != NULL);
  Verify333(iter->list != NULL);
  Verify333(iter->node != NULL);

  *payload = iter->node->payload;
}

bool LLIterator_Remove(LLIterator *iter,
                       LLPayloadFreeFnPtr payload_free_function) {
  Verify333(iter != NULL);
  Verify333(iter->list != NULL);
  Verify333(iter->node != NULL);

  // STEP 7: implement LLIterator_Remove.  This is the most
  // complex function you'll build.  There are several cases
  // to consider:
  // - degenerate case: the list becomes empty after deleting.
  // - degenerate case: iter points at head
  // - degenerate case: iter points at tail
  // - fully general case: iter points in the middle of a list,
  //                       and you have to "splice".
  //
  // Be sure to call the payload_free_function to free the payload
  // the iterator is pointing to, and also free any LinkedList
  // data structure element as appropriate.
  // case where there are no elements in the list, but you have an iterator
  // for whatever reason
  Verify333(payload_free_function != NULL);
  if (iter->list->num_elements == 0) {
    return false;
  } else if (iter->list->num_elements == 1) {
    // case where there is only one element, at first I thought I should free
    // the list and iterator, but after reading through the testsuite I realized
    // was naive, and I shouldn't erase or free data unless I am doing a free
    // fucntion or the spec explicitly states it
    Verify333(iter->list->head == iter->list->tail);
    Verify333(iter->node == iter->list->head);
    // free the node and payload, set everything to NULL, and num_elements = 0,
    // then return false because the spec says to
    payload_free_function(iter->node->payload);
    free(iter->node);
    iter->list->head = NULL;
    iter->list->tail = NULL;
    iter->list->num_elements = 0;
    iter->node = NULL;
    return false;
  } else if (iter->node == iter->list->head) {
    // case where the node is the head, set the head to the next
    // node, free the payload at the iter node, set the iterator to be
    // the new head, free the old head node, fix the new head's prev ptr
    // then decrement num_elements
    Verify333(iter->list->head != NULL);
    Verify333(iter->node->next != NULL);
    iter->list->head = iter->node->next;
    iter->node = iter->list->head;
    payload_free_function(iter->node->prev->payload);
    free(iter->node->prev);
    iter->node->prev = NULL;
    iter->list->num_elements -= 1;
    return true;
  } else if (iter->node == iter->list->tail) {
    // case where the iter is the tail, set the tail to the prev node
    // of the tail, free the payload at the iter node, set the iterator
    // to be the new tail, free the old tail node, fix the new tail's next
    // ptr, decrement num_elements
    Verify333(iter->list->tail != NULL);
    Verify333(iter->node->prev != NULL);
    Verify333(iter->list->tail->next == NULL);
    iter->list->tail = iter->node->prev;
    iter->node = iter->list->tail;
    payload_free_function(iter->node->next->payload);
    free(iter->node->next);
    iter->node->next = NULL;
    iter->list->num_elements -= 1;
    return true;
  } else {
    // case where the iterator is pointing to the middle of a list,
    // free the payload of the iter->node, set the iterator's next->prev
    // and prev->next to be the prev and next respectively, free the iter node
    // set the iterator to be the next node, and then decrement num_elements
    Verify333(iter->node->next != NULL);
    Verify333(iter->node->prev != NULL);
    iter->node->prev->next = iter->node->next;
    iter->node->next->prev = iter->node->prev;
    // need this for free, because the iter should be the freed node's successor
    LinkedListNode* ln = iter->node;
    iter->node = iter->node->next;
    payload_free_function(ln->payload);
    free(ln);
    iter->list->num_elements -= 1;
    return true;
  }
  // if you somehow get here, it will return false
  return false;
}


///////////////////////////////////////////////////////////////////////////////
// Helper functions

bool LLSlice(LinkedList *list, LLPayload_t *payload_ptr) {
  Verify333(payload_ptr != NULL);
  Verify333(list != NULL);

  // STEP 8 (SORRY I DELETED THE ORIGINAL COMMENT AND FORGOT
  // WHAT IT SAID)
  // check if the num_elements == 0, I am curious if we can ever
  // get 0 with nonNULL head and tail, so I left it in
  if (list->num_elements == 0) {
    Verify333(list->head == NULL);
    Verify333(list->tail == NULL);
    return false;
  } else if (list->num_elements == 1) {
    // case where there is only one element in the list, you must set
    // the list's head and tail to null, free the node, and set the num_elements
    // to 0
    Verify333(list->head == list->tail);
    *payload_ptr = list->head->payload;
    free(list->head);
    list->head = NULL;
    list->tail = NULL;
    list->num_elements = 0;
    return true;
  } else {
    // case where there are >= 2 elements in the list, you must set the tail
    // to the prev of the current tail, set the new tail's next to NULL, free
    // the old tail, decrement the list->num_elements
    Verify333(list->tail != NULL);
    Verify333(list->tail->next == NULL);
    LinkedListNode* ln = list->tail;
    *payload_ptr = list->tail->payload;
    list->tail = ln->prev;
    free(ln);
    list->tail->next = NULL;
    list->num_elements -= 1;
    return true;
  }
  // sure if you get here it will return false
  return false;
}

void LLIteratorRewind(LLIterator *iter) {
  iter->node = iter->list->head;
}
