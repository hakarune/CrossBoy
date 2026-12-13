#pragma once

#include <cstddef>
#include <string>

// THE READER SERVICE: who, if anyone, turns a linked web page into article
// text for RSS and Hacker News.
//
// By default nobody. The device fetches the page itself and keeps the article
// (rss::articleFromPage), so the only host that learns what is being read is
// the site that published it.
//
// A person who wants a stronger extractor can name one, opting in: the first
// line of /.crosspoint/reader-service.txt is a URL prefix the article's address
// is appended to, e.g. "https://r.jina.ai/" (Jina AI, now part of Elastic) or a
// self-hosted copy of the same reader. Whoever runs it sees the device's public
// IP address alongside the exact URL of every article opened, which is why it
// is never the default and the docs say so.
namespace reader_service {

constexpr const char* kPath = "/.crosspoint/reader-service.txt";

// The prefix, or "" when none is set (read the page on the device).
std::string prefix();

// What a page fetched directly may cost in memory. Raw HTML is several times
// the article in it, so this is larger than the extractor's cap.
constexpr size_t kMaxPageBytes = 384u * 1024u;

}  // namespace reader_service
