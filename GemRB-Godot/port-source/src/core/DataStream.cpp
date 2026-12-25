// SPDX-License-Identifier: GPL-2.0-or-later
#include "DataStream.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ie {

namespace {
struct MappedBuffer : ByteBuffer {
	~MappedBuffer() override
	{
		if (data && size) munmap(const_cast<uint8_t*>(data), size);
	}
};
struct OwnedBuffer : ByteBuffer {
	std::string bytes;
	explicit OwnedBuffer(std::string&& b) : bytes(std::move(b))
	{
		data = reinterpret_cast<const uint8_t*>(bytes.data());
		size = bytes.size();
	}
};

// GemRB core/Streams/DataStream.cpp GEM_ENCRYPTION_KEY
const uint8_t kEncryptionKey[64] = {
	0x88, 0xa8, 0x8f, 0xba, 0x8a, 0xd3, 0xb9, 0xf5, 0xed, 0xb1, 0xcf, 0xea, 0xaa, 0xe4, 0xb5, 0xfb,
	0xeb, 0x82, 0xf9, 0x90, 0xca, 0xc9, 0xb5, 0xe7, 0xdc, 0x8e, 0xb7, 0xac, 0xee, 0xf7, 0xe0, 0xca,
	0x8e, 0xea, 0xca, 0x80, 0xce, 0xc5, 0xad, 0xb7, 0xc4, 0xd0, 0x84, 0x93, 0xd5, 0xf0, 0xeb, 0xc8,
	0xb4, 0x9d, 0xcc, 0xaf, 0xa5, 0x95, 0xba, 0x99, 0x87, 0xd2, 0x9d, 0xe3, 0x91, 0xba, 0x90, 0xca
};
} // namespace

std::shared_ptr<ByteBuffer> MapFile(const std::string& path)
{
	int fd = open(path.c_str(), O_RDONLY);
	if (fd < 0) return nullptr;
	struct stat st {};
	if (fstat(fd, &st) != 0) {
		close(fd);
		return nullptr;
	}
	auto buf = std::make_shared<MappedBuffer>();
	if (st.st_size > 0) {
		void* p = mmap(nullptr, size_t(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
		if (p == MAP_FAILED) {
			close(fd);
			return nullptr;
		}
		buf->data = static_cast<const uint8_t*>(p);
		buf->size = size_t(st.st_size);
	}
	close(fd);
	return buf;
}

std::shared_ptr<ByteBuffer> OwnBytes(std::string&& bytes)
{
	return std::make_shared<OwnedBuffer>(std::move(bytes));
}

DataStream::DataStream(std::shared_ptr<ByteBuffer> buf, size_t off, size_t len, std::string name)
	: filename(std::move(name)), buffer(std::move(buf)), offset(off), length(len)
{
}

std::unique_ptr<DataStream> DataStream::OpenFile(const std::string& path)
{
	auto buf = MapFile(path);
	if (!buf) return nullptr;
	auto slash = path.find_last_of('/');
	size_t len = buf->size;
	return std::make_unique<DataStream>(std::move(buf), 0, len, slash == std::string::npos ? path : path.substr(slash + 1));
}

struct DataStream::WritableBuffer : ByteBuffer {
	std::string bytes;
	void Sync()
	{
		data = reinterpret_cast<const uint8_t*>(bytes.data());
		size = bytes.size();
	}
};

std::unique_ptr<DataStream> DataStream::CreateWritable(size_t size, std::string name)
{
	auto buf = std::make_shared<WritableBuffer>();
	buf->bytes.assign(size, '\0');
	buf->Sync();
	auto s = std::make_unique<DataStream>(buf, 0, size, std::move(name));
	s->writable = std::move(buf);
	return s;
}

DataStream::strret_t DataStream::Write(const void* src, size_t n)
{
	if (!writable) return -1;
	if (pos + n > writable->bytes.size()) {
		writable->bytes.resize(pos + n, '\0');
	}
	if (n) std::memcpy(writable->bytes.data() + pos, src, n);
	writable->Sync();
	pos += n;
	if (pos > length) length = pos;
	return strret_t(n);
}

DataStream::strret_t DataStream::WriteFilling(size_t len)
{
	static const char zerobuf[256] = {};

	strret_t ret = 0;
	while (len >= sizeof(zerobuf)) {
		ret += Write(zerobuf, sizeof(zerobuf));
		len -= sizeof(zerobuf);
	}

	ret += Write(zerobuf, len);
	return ret;
}

bool DataStream::Read(void* dst, size_t n)
{
	if (pos + n > length) return false;
	if (n) std::memcpy(dst, base() + pos, n);
	pos += n;
	return true;
}

bool DataStream::ReadFixed(std::string& out, size_t n)
{
	if (pos + n > length) return false;
	const char* p = reinterpret_cast<const char*>(base() + pos);
	out.assign(p, strnlen(p, n));
	pos += n;
	return true;
}

bool DataStream::ReadLine(std::string& out, size_t maxlen)
{
	if (pos >= length) return false;
	out.clear();
	const uint8_t* b = base();
	size_t i = 0;
	const size_t limit = maxlen ? maxlen - 1 : npos;
	while (pos < length && i < limit) {
		char ch = char(b[pos++]);
		++i;
		if (ch == '\r') {
			if (pos < length && b[pos] == '\n') ++pos;
			break;
		}
		if (ch == '\n') break;
		if (ch == '\t') ch = ' ';
		out.push_back(ch);
	}
	return true;
}

bool DataStream::CheckEncrypted()
{
	if (length < 2 || base()[0] != 0xFF || base()[1] != 0xFF) {
		pos = 0;
		return false;
	}
	std::string plain(reinterpret_cast<const char*>(base() + 2), length - 2);
	for (size_t i = 0; i < plain.size(); ++i) {
		plain[i] = char(uint8_t(plain[i]) ^ kEncryptionKey[i & 63]);
	}
	length = plain.size();
	buffer = OwnBytes(std::move(plain));
	offset = 0;
	pos = 0;
	return true;
}

std::unique_ptr<DataStream> DataStream::Slice(size_t off, size_t len) const
{
	if (off > length || len > length - off) return nullptr;
	return std::make_unique<DataStream>(buffer, offset + off, len, filename);
}

} // namespace ie
