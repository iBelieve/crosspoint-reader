#pragma once

#include <AnswerLog.h>
#include <CardFile.h>
#include <StudyQueue.h>

#include <cstdint>

// The open card file with the answers given on it, shared by the flashcard screens.
struct FlashcardSession {
  flashcards::CardFile cards;
  flashcards::AnswerLog answers{"/flashcards/answers.log"};
  flashcards::StudyQueue queue;

  flashcards::CardFileStatus open();

  // Unix seconds, or 0 while the clock has not been set.
  static uint32_t now();
};
