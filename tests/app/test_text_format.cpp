#include <doctest/doctest.h>

#include <string>

#include "text_format.h"

namespace {
	gedcomx::Address fullAddress() {
		gedcomx::Address a;
		a.street = "12 Main St";
		a.city = "Ur";
		a.stateOrProvince = "Dhi Qar";
		a.postalCode = "12345";
		a.country = "Iraq";
		return a;
	}
}

TEST_CASE("A full address lists street, city, state, and postal code, then country") {
	const std::string expected = "12 Main St, Ur, Dhi Qar 12345, Iraq";
	CHECK(whp::addressSummary(fullAddress()) == expected);
}

TEST_CASE("Empty address parts leave no stray commas") {
	gedcomx::Address a;
	a.city = "Ur";
	a.country = "Iraq";
	const std::string expected = "Ur, Iraq";
	CHECK(whp::addressSummary(a) == expected);
}

TEST_CASE("A street alone is shown") {
	gedcomx::Address a;
	a.street = "12 Main St";
	const std::string expected = "12 Main St";
	CHECK(whp::addressSummary(a) == expected);
}

TEST_CASE("State and postal code join with a space, whichever one is missing") {
	gedcomx::Address a = fullAddress();
	a.postalCode.clear();
	const std::string noPostal = "12 Main St, Ur, Dhi Qar, Iraq";
	CHECK(whp::addressSummary(a) == noPostal);

	a = fullAddress();
	a.stateOrProvince.clear();
	const std::string noState = "12 Main St, Ur, 12345, Iraq";
	CHECK(whp::addressSummary(a) == noState);
}

TEST_CASE("An empty address gives empty text") {
	CHECK(whp::addressSummary(gedcomx::Address{}).empty());
}

TEST_CASE("joinNonEmpty skips empty parts") {
	const std::string expected = "a - c";
	CHECK(whp::joinNonEmpty({ "a", "", "c" }, " - ") == expected);
}

TEST_CASE("joinNonEmpty of nothing but empty parts is empty") {
	CHECK(whp::joinNonEmpty({ "", "" }, ", ").empty());
	CHECK(whp::joinNonEmpty({}, ", ").empty());
}

TEST_CASE("copyToBuffer copies, truncates and always terminates") {
	char buf[6];
	whp::copyToBuffer(buf, "hello world");
	CHECK(std::string(buf) == "hello");
	whp::copyToBuffer(buf, "hi");
	CHECK(std::string(buf) == "hi");
	whp::copyToBuffer(buf, "");
	CHECK(std::string(buf).empty());
}

TEST_CASE("copyToBuffer never cuts a UtF-8 character in half") {
	char buf[4];  // room for 3 bytes and the terminator
	whp::copyToBuffer(buf, "ab\xD7\x90\xD7\x91");  // "ab" then two 2-byte Hebrew letters
	CHECK(std::string(buf) == "ab");  // the third byte would be half of a letter, so it is left out
	char wide[5];
	whp::copyToBuffer(wide, "ab\xD7\x90\xD7\x91");
	CHECK(std::string(wide) == "ab\xD7\x90");  // 4 bytes fit: "ab" plus one whole letter
}

TEST_CASE("copyToBuffer with a pointer and a size") {
	char big[16];
	char* p = big;
	whp::copyToBuffer(p, 4, "abcdef");
	CHECK(std::string(p) == "abc");
	whp::copyToBuffer(p, 0, "x");  // size 0: writes nothing
	CHECK(std::string(p) == "abc");
}
