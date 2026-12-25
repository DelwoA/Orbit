#include "Fetch.h"
#include "Files.h"

#import <Foundation/Foundation.h>

#include <atomic>
#include <cerrno>
#include <unistd.h>

using namespace orbit::update;

/** One request. It hands on the bytes that were asked for and throws away the rest. */
@interface OrbitFetch : NSObject <NSURLSessionDataDelegate>
{
@public
	int64_t from;                                              // the first byte that is wanted, and how many
	int64_t size;
	int64_t whole;                                             // of the file, or -1 when it is not known
	int file;                                                  // written to at the same places, or -1
	std::string text;                                          // used without a file
	std::atomic<int64_t> got;
	std::atomic<bool> diskFull;
	bool complete;                                             // it ended without an error, so nothing was cut off
	int64_t skip;                                              // bytes that come before the first wanted one
	dispatch_semaphore_t ended;
}
@end

@implementation OrbitFetch

- (void)URLSession:(NSURLSession*)session task:(NSURLSessionTask*)task willPerformHTTPRedirection:(NSHTTPURLResponse*)response newRequest:(NSURLRequest*)request
	completionHandler:(void (^)(NSURLRequest*))go
{
	// GitHub sends downloads on to its file servers. Never to an address without https; a rehearsal on this Mac may stay on it.
	NSURL* first = task.originalRequest.URL;
	const BOOL secure = [request.URL.scheme isEqualToString:@"https"];
	const BOOL rehearsal = [first.scheme isEqualToString:@"http"] && [request.URL.scheme isEqualToString:@"http"] && [request.URL.host isEqualToString:first.host];
	if (!secure && !rehearsal) { logLine("refused to go on to %s", request.URL.absoluteString.UTF8String); }
	go(secure || rehearsal ? request : nil);
}

- (void)URLSession:(NSURLSession*)session dataTask:(NSURLSessionDataTask*)task didReceiveResponse:(NSURLResponse*)response
	completionHandler:(void (^)(NSURLSessionResponseDisposition))go
{
	NSHTTPURLResponse* http = [response isKindOfClass:NSHTTPURLResponse.class] ? (NSHTTPURLResponse*)response : nil;
	bool good = false;
	if (http.statusCode == 206)
	{
		long long first = -1, last = -1, all = -1;
		NSString* range = [http valueForHTTPHeaderField:@"Content-Range"];
		good = range && std::sscanf(range.UTF8String, "bytes %lld-%lld/%lld", &first, &last, &all) == 3 && first == from && last >= first && all == whole;
		skip = 0;
	}
	else if (http.statusCode == 200)
	{
		// The whole file, because nothing else was asked for or because something on the way cannot do parts.
		good = whole < 0 || response.expectedContentLength < 0 || response.expectedContentLength == whole;
		skip = from;
	}
	if (!good) { logLine("answer %ld, %s", long(http.statusCode), [[http valueForHTTPHeaderField:@"Content-Range"] ?: @"no range" UTF8String]); }
	go(good ? NSURLSessionResponseAllow : NSURLSessionResponseCancel);
}

- (void)URLSession:(NSURLSession*)session dataTask:(NSURLSessionDataTask*)task didReceiveData:(NSData*)data
{
	[data enumerateByteRangesUsingBlock:^(const void* bytes, NSRange range, BOOL* stop)
	{
		const char* at = static_cast<const char*>(bytes);
		int64_t count = int64_t(range.length);
		const int64_t unwanted = std::min(self->skip, count);
		self->skip -= unwanted;
		at += unwanted;
		count = std::min(count - unwanted, self->size - self->got);
		if (self->file < 0) { self->text.append(at, size_t(count)); self->got += count; return; }
		while (count > 0)
		{
			const ssize_t written = pwrite(self->file, at, size_t(count), self->from + self->got);
			if (written <= 0)
			{
				logLine("cannot write the download: %s", std::strerror(errno));
				self->diskFull = true;
				*stop = YES;
				[task cancel];
				return;
			}
			at += written;
			count -= written;
			self->got += written;
		}
	}];
	if (file >= 0 && got >= size) { [task cancel]; }                // the rest of a whole file that nobody needs
}

- (void)URLSession:(NSURLSession*)session task:(NSURLSessionTask*)task didCompleteWithError:(NSError*)error
{
	if (error && error.code != NSURLErrorCancelled) { logLine("%s", error.localizedDescription.UTF8String); }
	complete = !error;
	dispatch_semaphore_signal(ended);
}

@end

namespace orbit::update
{
static NSURLSession* session(OrbitFetch* fetch)
{
	NSURLSessionConfiguration* how = NSURLSessionConfiguration.ephemeralSessionConfiguration;
	how.HTTPCookieAcceptPolicy = NSHTTPCookieAcceptPolicyNever;
	how.HTTPShouldSetCookies = NO;
	how.URLCache = nil;
	how.URLCredentialStorage = nil;
	how.timeoutIntervalForRequest = 60;                             // without a single byte
	how.TLSMinimumSupportedProtocolVersion = tls_protocol_version_TLSv12;
	// macOS would send its version and the language of the player.
	how.HTTPAdditionalHeaders = @{@"User-Agent": @"Orbit", @"Accept-Language": @"en", @"Accept-Encoding": @"identity"};
	return [NSURLSession sessionWithConfiguration:how delegate:fetch delegateQueue:nil];
}

/** False when `more` stopped it. */
static bool run(OrbitFetch* fetch, const std::string& address, const std::function<bool(int64_t)>& more)
{
	@autoreleasepool
	{
		NSURL* url = [NSURL URLWithString:@(address.c_str())];
		if (!url) { logLine("not an address: %s", address.c_str()); return true; }
		NSMutableURLRequest* request = [NSMutableURLRequest requestWithURL:url];
		if (fetch->whole >= 0 && fetch->size < fetch->whole)
		{
			[request setValue:[NSString stringWithFormat:@"bytes=%lld-%lld", fetch->from, fetch->from + fetch->size - 1] forHTTPHeaderField:@"Range"];
		}
		fetch->ended = dispatch_semaphore_create(0);
		NSURLSession* one = session(fetch);
		NSURLSessionDataTask* task = [one dataTaskWithRequest:request];
		[task resume];
		bool stopped = false;
		while (dispatch_semaphore_wait(fetch->ended, dispatch_time(DISPATCH_TIME_NOW, 400 * int64_t(NSEC_PER_MSEC))) != 0)
		{
			if (!stopped && !more(fetch->got)) { stopped = true; [task cancel]; }
		}
		[one finishTasksAndInvalidate];
		return !stopped;
	}
}

bool fetchText(const std::string& address, int64_t most, std::string& out)
{
	OrbitFetch* fetch = [OrbitFetch new];
	fetch->size = most + 1;                                         // one more, to see that it is too large
	fetch->whole = -1;
	fetch->file = -1;
	run(fetch, address, [](int64_t) { return true; });
	const bool good = fetch->complete && fetch->got > 0 && fetch->got <= most;
	out = good ? std::move(fetch->text) : std::string();
	return good;
}

Fetched fetchPiece(const std::string& address, int64_t whole, const Piece& piece, int64_t done, int into, const std::function<bool(int64_t)>& more)
{
	OrbitFetch* fetch = [OrbitFetch new];
	fetch->from = piece.at + done;
	fetch->size = piece.size - done;
	fetch->whole = whole;
	fetch->file = into;
	if (fetch->size <= 0) { return Fetched::All; }
	if (!run(fetch, address, more)) { return Fetched::Stopped; }
	if (fetch->diskFull) { return Fetched::DiskFull; }
	if (!more(fetch->got)) { return Fetched::Stopped; }
	return fetch->got == fetch->size ? Fetched::All : Fetched::Broken;
}
}
