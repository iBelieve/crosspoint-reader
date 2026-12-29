#include "AnswerLog.h"

#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace flashcards {
namespace {

uint32_t recordCrc(const AnswerRecord& record) { return crc32Update(0, &record, offsetof(AnswerRecord, crc32)); }

enum class HeaderState : uint8_t { Valid, Damaged, Unusable };

HeaderState checkHeader(HalFile& file) {
  AnswerLogHeader header{};
  if (!file.seekSet(0) || file.read(&header, sizeof(header)) != static_cast<int>(sizeof(header))) {
    return HeaderState::Unusable;
  }
  // The records have checksums of their own, so they are still good.
  if (memcmp(header.magic, ANSWER_LOG_MAGIC, sizeof(header.magic)) != 0) return HeaderState::Damaged;
  const bool known = header.version == ANSWER_LOG_VERSION && header.recordBytes == sizeof(AnswerRecord);
  return known ? HeaderState::Valid : HeaderState::Unusable;
}

bool writeHeader(HalFile& file) {
  AnswerLogHeader header{};
  memcpy(header.magic, ANSWER_LOG_MAGIC, sizeof(header.magic));
  header.version = ANSWER_LOG_VERSION;
  header.recordBytes = sizeof(AnswerRecord);
  return file.seekSet(0) && file.write(&header, sizeof(header)) == sizeof(header);
}

// The folder is missing on a new SD card, and opening a file does not create it.
bool makeFolder(const char* path) {
  const char* const end = strrchr(path, '/');
  char folder[64];
  if (!end || end == path || static_cast<size_t>(end - path) >= sizeof(folder)) return false;
  memcpy(folder, path, end - path);
  folder[end - path] = '\0';
  return Storage.ensureDirectoryExists(folder);
}

// Leaves `file` ready for the next record and returns its offset, or 0 on failure.
uint64_t prepareForAppend(HalFile& file) {
  const uint64_t size = file.fileSize64();
  if (size < sizeof(AnswerLogHeader)) {
    // New, or power was lost while the header was being written.
    if ((size > 0 && !file.truncate(0)) || !writeHeader(file)) return 0;
    return sizeof(AnswerLogHeader);
  }
  const HeaderState header = checkHeader(file);
  if (header == HeaderState::Unusable || (header == HeaderState::Damaged && !writeHeader(file))) return 0;
  const uint64_t partial = (size - sizeof(AnswerLogHeader)) % sizeof(AnswerRecord);
  const uint64_t end = size - partial;
  if (partial > 0 && !file.truncate(end)) return 0;
  return file.seekSet(end) ? end : 0;
}

}  // namespace

// Creates a missing log. Asking whether it exists would not tell a missing file
// from a card that cannot be read, and then answered cards would come back.
HalFile AnswerLog::open() {
  HalFile file = Storage.open(path, O_RDWR | O_CREAT);
  if (!file && makeFolder(path)) file = Storage.open(path, O_RDWR | O_CREAT);
  if (!file) {
    LOG_ERR("ANSWERS", "cannot open %s", path);
    return file;
  }
  if (unconfirmedAt == 0) return file;
  if (file.fileSize64() > unconfirmedAt && !file.truncate(unconfirmedAt)) {
    LOG_ERR("ANSWERS", "could not remove an unsaved answer");
    file.close();
    return HalFile();
  }
  if (!file.close()) return HalFile();
  unconfirmedAt = 0;
  return Storage.open(path, O_RDWR | O_CREAT);
}

bool AnswerLog::append(const Answer& answer) { return appendRecord(answer, answer.kind); }

bool AnswerLog::undo(const Answer& answer) { return appendRecord(answer, ANSWER_UNDO); }

bool AnswerLog::markSending() { return appendRecord({}, ANSWER_SENDING); }

bool AnswerLog::readForUpload(LogBytes& out) {
  out = {};
  HalFile file = open();
  if (!file) return false;
  const bool empty = file.fileSize64() < sizeof(AnswerLogHeader) + sizeof(AnswerRecord);
  file.close();
  if (empty) return true;
  if (!markSending()) return false;

  file = open();
  if (!file) return false;
  const size_t length = static_cast<size_t>(file.fileSize64());
  out.data = makeUniqueNoThrow<uint8_t[]>(length);
  if (!out.data) {
    LOG_ERR("ANSWERS", "OOM: %u-byte upload", static_cast<unsigned>(length));
  }
  const bool ok = out.data && file.seekSet(0) && file.read(out.data.get(), length) == static_cast<int>(length);
  file.close();
  if (!ok) {
    out = {};
    return false;
  }
  out.length = length;
  return true;
}

bool AnswerLog::appendRecord(const Answer& answer, const uint8_t kind) {
  AnswerRecord record{};
  record.cardId = answer.cardId;
  record.answeredAtMs = answer.answeredAtMs;
  record.setId = answer.setId;
  record.takenMs = answer.takenMs;
  record.kind = kind;
  record.crc32 = recordCrc(record);

  HalFile file = open();
  if (!file) return false;
  const uint64_t offset = prepareForAppend(file);
  if (offset == 0) {
    LOG_ERR("ANSWERS", "%s is not a usable answer log", path);
    file.close();
    return false;
  }
  if (file.write(&record, sizeof(record)) != sizeof(record)) {
    LOG_ERR("ANSWERS", "write failed");
    // A partial record is also dropped by the next append.
    file.truncate(offset);
    file.close();
    return false;
  }
  if (!file.close()) {
    LOG_ERR("ANSWERS", "close failed");
    unconfirmedAt = offset;
    // Now rather than on the next use, in case the reader is switched off.
    if (HalFile again = open()) again.close();
    return false;
  }
  return true;
}

bool AnswerLog::read(const uint32_t setId, AnswerList& out) {
  out = {};
  HalFile file = open();
  if (!file) return false;
  const uint64_t size = file.fileSize64();
  if (size < sizeof(AnswerLogHeader)) {
    file.close();
    return true;
  }
  if (checkHeader(file) == HeaderState::Unusable) {
    LOG_ERR("ANSWERS", "%s is not a usable answer log", path);
    file.close();
    return false;
  }

  const size_t total = static_cast<size_t>((size - sizeof(AnswerLogHeader)) / sizeof(AnswerRecord));
  constexpr size_t CHUNK_RECORDS = 32;
  const auto chunk = makeUniqueNoThrow<AnswerRecord[]>(CHUNK_RECORDS);
  out.items = makeUniqueNoThrow<Answer[]>(total);
  if (!chunk || !out.items) {
    LOG_ERR("ANSWERS", "OOM: %u bytes",
            static_cast<unsigned>(total * sizeof(Answer) + CHUNK_RECORDS * sizeof(AnswerRecord)));
    out = {};
    file.close();
    return false;
  }

  for (size_t done = 0; done < total;) {
    const size_t batch = std::min(CHUNK_RECORDS, total - done);
    const size_t bytes = batch * sizeof(AnswerRecord);
    if (file.read(chunk.get(), bytes) != static_cast<int>(bytes)) {
      LOG_ERR("ANSWERS", "read failed");
      out = {};
      file.close();
      return false;
    }
    for (size_t i = 0; i < batch; i++) {
      const AnswerRecord& record = chunk[i];
      if (record.crc32 != recordCrc(record) || record.kind > static_cast<uint8_t>(CardAction::UnmarkNote)) {
        out.damaged++;
        continue;
      }
      if (record.kind == ANSWER_SENDING) {
        out.sent = out.count;
        continue;
      }
      if (record.setId != setId) continue;
      if (record.kind != ANSWER_UNDO) {
        out.items[out.count++] = Answer{record.cardId, record.answeredAtMs, record.setId, record.takenMs, record.kind};
        continue;
      }
      for (size_t k = out.count; k-- > out.sent;) {
        if (out.items[k].cardId != record.cardId || out.items[k].answeredAtMs != record.answeredAtMs) continue;
        std::move(out.items.get() + k + 1, out.items.get() + out.count, out.items.get() + k);
        out.count--;
        break;
      }
    }
    done += batch;
  }
  file.close();
  if (out.damaged > 0) {
    LOG_ERR("ANSWERS", "skipped %u damaged records", static_cast<unsigned>(out.damaged));
  }
  return true;
}

bool AnswerLog::clear(const uint32_t currentSetId) {
  AnswerList current;
  if (!read(currentSetId, current)) return false;
  if (current.count > 0) {
    LOG_ERR("ANSWERS", "kept: %u answers are for the current cards", static_cast<unsigned>(current.count));
    return false;
  }
  return Storage.remove(path);
}

}  // namespace flashcards
