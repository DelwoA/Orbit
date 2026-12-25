#include "OrbitCore/Chunk.h"

#include <cstring>

namespace orbit
{
namespace
{
/** Reads the header of a map file, a small JSON object of objects. It knows only what binfile.py writes. */
class Header
{
public:
	explicit Header(std::string_view text) : s(text) {}

	bool skip(char c)
	{
		while (at < s.size() && (s[at] == ' ' || s[at] == ',' || s[at] == ':')) { ++at; }
		if (at >= s.size() || s[at] != c) { return false; }
		++at;
		return true;
	}
	bool text(std::string_view& out)
	{
		if (!skip('"')) { return false; }
		const size_t from = at;
		while (at < s.size() && s[at] != '"') { ++at; }
		if (at >= s.size()) { return false; }
		out = s.substr(from, at++ - from);
		return true;
	}
	bool number(size_t& out)
	{
		while (at < s.size() && (s[at] == ' ' || s[at] == ',' || s[at] == ':')) { ++at; }
		const size_t from = at;
		out = 0;
		while (at < s.size() && s[at] >= '0' && s[at] <= '9' && at - from < 12) { out = out * 10 + static_cast<size_t>(s[at++] - '0'); }
		return at > from;
	}

private:
	std::string_view s;
	size_t at = 0;
};
}

bool Arrays::read(std::vector<uint8_t> unpacked)
{
	all.clear();
	entries.clear();
	uint32_t head = 0;
	if (unpacked.size() < sizeof(head)) { return false; }
	std::memcpy(&head, unpacked.data(), sizeof(head));
	const size_t data = sizeof(head) + static_cast<size_t>(head);
	if (data > unpacked.size()) { return false; }

	std::vector<Entry> found;
	Header h({reinterpret_cast<const char*>(unpacked.data()) + sizeof(head), head});
	if (!h.skip('{')) { return false; }
	std::string_view name;
	while (h.text(name))
	{
		Entry e{name, Kind::Byte, 0, 0};
		if (!h.skip('{')) { return false; }
		std::string_view key;
		bool known = false;
		while (h.text(key))
		{
			if (key == "type")
			{
				std::string_view type;
				if (!h.text(type)) { return false; }
				known = type == "float32" || type == "int32" || type == "uint8";
				e.kind = type == "float32" ? Kind::Float : type == "int32" ? Kind::Int : Kind::Byte;
			}
			else if (key == "shape")
			{
				size_t n = 0;
				if (!h.skip('[')) { return false; }
				while (h.number(n)) {}
				if (!h.skip(']')) { return false; }
			}
			else if (key == "at") { if (!h.number(e.at)) { return false; } }
			else if (key == "size") { if (!h.number(e.size)) { return false; } }
			else { return false; }
		}
		if (!h.skip('}') || !known) { return false; }
		if (e.at > unpacked.size() - data || e.size > unpacked.size() - data - e.at) { return false; }
		found.push_back(e);
	}
	if (!h.skip('}')) { return false; }

	// The arrays lie directly behind each other, so numbers of four bytes can start anywhere. Move them to where they may be read.
	size_t room = head;
	for (Entry& e : found) { room = (room + 15) / 16 * 16 + e.size; }
	all.resize(room);
	std::memcpy(all.data(), unpacked.data() + sizeof(head), head);
	size_t to = head;
	for (Entry& e : found)
	{
		to = (to + 15) / 16 * 16;
		if (e.size) { std::memcpy(all.data() + to, unpacked.data() + data + e.at, e.size); }
		e.at = to;
		e.name = {reinterpret_cast<const char*>(all.data()) + (reinterpret_cast<const uint8_t*>(e.name.data()) - unpacked.data() - sizeof(head)), e.name.size()};
		to += e.size;
	}
	entries = std::move(found);
	return true;
}

const Arrays::Entry* Arrays::find(std::string_view name) const
{
	for (const Entry& e : entries) { if (e.name == name) { return &e; } }
	return nullptr;
}

float HeightField::at(float x, float z) const
{
	if (height.size() != static_cast<size_t>(Side * Side)) { return 0; }
	const float fx = std::clamp(x / Step, 0.0f, Side - 1.001f), fz = std::clamp(z / Step, 0.0f, Side - 1.001f);
	const int i = static_cast<int>(fx), j = static_cast<int>(fz);
	const float u = fx - static_cast<float>(i), v = fz - static_cast<float>(j);
	const auto h = [&](int a, int b) { return height[static_cast<size_t>(b * Side + a)]; };
	const float p = h(i + 1, j), q = h(i, j + 1);
	return u + v < 1 ? h(i, j) + (p - h(i, j)) * u + (q - h(i, j)) * v
	                 : h(i + 1, j + 1) + (q - h(i + 1, j + 1)) * (1 - u) + (p - h(i + 1, j + 1)) * (1 - v);
}
}
