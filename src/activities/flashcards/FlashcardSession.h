#pragma once

#include <AnswerLog.h>
#include <CardFile.h>
#include <CardSync.h>
#include <StudyQueue.h>

#include <cstdint>

// The open card file with the answers given on it, shared by the flashcard screens.
struct FlashcardSession {
  static constexpr flashcards::SyncPaths PATHS{
      .cards = "/flashcards/cards.bin", .newCards = "/flashcards/cards.new", .answers = "/flashcards/answers.log"};

  flashcards::CardFile cards;
  flashcards::AnswerLog answers{PATHS.answers};
  flashcards::StudyQueue queue;

  flashcards::CardFileStatus open();

  // Unix seconds, or 0 while the clock has not been set.
  static uint32_t now();
};
