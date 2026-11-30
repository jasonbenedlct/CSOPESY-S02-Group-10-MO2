#include "emulator.hpp"

#include <fstream>
#include <sstream>

void MemoryManager::initialize(const Config& config) {
    frameSize_ = config.frameSize;
    frames_.assign(config.maxMem / config.frameSize, Frame());
    backing_.clear();
    pagedIn_ = pagedOut_ = useClock_ = 0;
    backingDirty_ = true;
    flushBacking();
}

void MemoryManager::flushBacking() {
    if (!backingDirty_) return;
    std::ofstream file("csopesy-backing-store.txt", std::ios::trunc);
    if (!file) return;
    file << "# CSOPESY backing store: pid page data_hex\n";
    file << "# frame size: " << frameSize_ << " bytes, pages stored: " << backing_.size() << '\n';
    static const char* hex = "0123456789ABCDEF";
    for (const auto& [key, data] : backing_) {
        file << key.first << ' ' << key.second << ' ';
        for (uint8_t byte : data) file << hex[byte >> 4] << hex[byte & 0x0F];
        file << '\n';
    }
    file.flush();
    if (file) backingDirty_ = false;
}

bool MemoryManager::readBackingPage(const std::pair<int, int>& key, std::vector<uint8_t>& data) const {
    std::ifstream file("csopesy-backing-store.txt");
    if (!file) return false;
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        int pid, page;
        std::string encoded;
        if (!(row >> pid >> page >> encoded) || pid != key.first || page != key.second) continue;
        if (encoded.size() != frameSize_ * 2) return false;
        auto nibble = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        std::vector<uint8_t> loaded(frameSize_);
        for (size_t i = 0; i < loaded.size(); ++i) {
            int high = nibble(encoded[i * 2]), low = nibble(encoded[i * 2 + 1]);
            if (high < 0 || low < 0) return false;
            loaded[i] = static_cast<uint8_t>((high << 4) | low);
        }
        data = std::move(loaded);
        return true;
    }
    return false;
}

int MemoryManager::ensurePage(Process& process, int page, const std::map<int, PP>& processes) {
    if (page < 0 || page >= process.pages) return -1;
    int frameIndex = process.pageTable[page];
    if (frameIndex >= 0) {
        frames_[frameIndex].lastUse = ++useClock_;
        return frameIndex;
    }

    const std::pair<int, int> key{process.id, page};
    std::vector<uint8_t> loaded;
    auto stored = backing_.find(key);
    const bool wasSwapped = stored != backing_.end();
    if (wasSwapped && !readBackingPage(key, loaded)) loaded = stored->second;

    for (size_t i = 0; i < frames_.size(); ++i) {
        if (frames_[i].pid < 0) { frameIndex = static_cast<int>(i); break; }
    }
    if (frameIndex < 0) {
        u64 oldest = ~0ULL;
        for (size_t i = 0; i < frames_.size(); ++i) {
            if (frames_[i].lastUse < oldest) {
                oldest = frames_[i].lastUse;
                frameIndex = static_cast<int>(i);
            }
        }
        Frame& victim = frames_[frameIndex];
        backing_[{victim.pid, victim.page}] = victim.data;
        backingDirty_ = true;
        ++pagedOut_;
        auto owner = processes.find(victim.pid);
        if (owner != processes.end()) owner->second->pageTable[victim.page] = -1;
        victim.pid = -1;
        flushBacking();
    }

    Frame& frame = frames_[frameIndex];
    if (wasSwapped) {
        frame.data = std::move(loaded);
        backing_.erase(key);
        backingDirty_ = true;
    } else {
        frame.data.assign(frameSize_, 0);
    }
    frame.pid = process.id;
    frame.page = page;
    frame.lastUse = ++useClock_;
    process.pageTable[page] = frameIndex;
    ++pagedIn_;
    if (backingDirty_) flushBacking();
    return frameIndex;
}

uint8_t MemoryManager::readByte(Process& process, u64 address, const std::map<int, PP>& processes) {
    int frameIndex = ensurePage(process, static_cast<int>(address / frameSize_), processes);
    return frameIndex < 0 ? 0 : frames_[frameIndex].data[address % frameSize_];
}

void MemoryManager::writeByte(Process& process, u64 address, uint8_t value, const std::map<int, PP>& processes) {
    int frameIndex = ensurePage(process, static_cast<int>(address / frameSize_), processes);
    if (frameIndex >= 0) frames_[frameIndex].data[address % frameSize_] = value;
}

uint16_t MemoryManager::read16(Process& process, u64 address, const std::map<int, PP>& processes) {
    return readByte(process, address, processes) |
           (static_cast<uint16_t>(readByte(process, address + 1, processes)) << 8);
}

void MemoryManager::write16(Process& process, u64 address, uint16_t value, const std::map<int, PP>& processes) {
    writeByte(process, address, static_cast<uint8_t>(value & 0xFF), processes);
    writeByte(process, address + 1, static_cast<uint8_t>(value >> 8), processes);
}

void MemoryManager::freeProcessMemory(Process& process) {
    for (int page = 0; page < process.pages; ++page) {
        if (process.pageTable[page] < 0) continue;
        Frame& frame = frames_[process.pageTable[page]];
        frame.pid = -1;
        frame.lastUse = 0;
        process.pageTable[page] = -1;
    }
    for (auto it = backing_.begin(); it != backing_.end();) {
        if (it->first.first == process.id) {
            it = backing_.erase(it);
            backingDirty_ = true;
        } else ++it;
    }
    flushBacking();
}

u64 MemoryManager::residentBytes(const Process& process) const {
    u64 bytes = 0;
    for (int frame : process.pageTable) if (frame >= 0) bytes += frameSize_;
    return bytes;
}

u64 MemoryManager::usedBytes() const {
    u64 bytes = 0;
    for (const Frame& frame : frames_) if (frame.pid >= 0) bytes += frameSize_;
    return bytes;
}
