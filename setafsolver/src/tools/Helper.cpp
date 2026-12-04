#include "../../header/tools/Helper.hpp"
#include <string>
#include <charconv>
#include <cmath>

using namespace std;

/**
 * Tries to parse the whole string to a number the given type T.
 * Accepts no leading whitespace and no sign for unsigned types. Fails if the value is out of range and does not wrap around.
 */
template <typename T>
static optional<T> tryParseNumber(string const& s)
{
	T value;
	auto end = s.data() + s.size();
	auto [parsedEnd, error] = from_chars(s.data(), end, value);
	if (error != errc() || parsedEnd != end)
		return {};
	else
		return value;
}

optional<unsigned short> Helper::tryParseUShort(string const& s)
{
	return tryParseNumber<unsigned short>(s);
}

optional<unsigned int> Helper::tryParseUInt(string const& s)
{
	return tryParseNumber<unsigned int>(s);
}

optional<unsigned long> Helper::tryParseULong(string const& s)
{
	return tryParseNumber<unsigned long>(s);
}

optional<double> Helper::tryParseDouble(string const& s)
{
	auto value = tryParseNumber<double>(s);
	//from_chars also accepts inf and nan, thus we exclude them here
	if (value && !isfinite(*value))
		return {};
	else
		return value;
}

void Helper::signal_handler(int signal)
{
	switch (signal)
	{
		case SIGINT:
			signalStatus = (sig_atomic_t)SignalType::Interrupt;
			break;
		case SIGTERM:
		case SIGHUP:
			signalStatus = (sig_atomic_t)SignalType::Terminate;
			break;
		case SIGALRM:
			signalStatus = (sig_atomic_t)SignalType::Alarm;
			break;
		default:
			signalStatus = (sig_atomic_t)SignalType::Other;
			break;
	}
}

Helper::SignalType Helper::getSignalType()
{
	return (SignalType)signalStatus;
}

void Helper::registerSignalHandlers()
{
	if (getSignalType() == SignalType::NotInitialized)
	{
		signal(SIGINT, signal_handler);
		signal(SIGTERM, signal_handler);
		signal(SIGALRM, signal_handler);

		//If SIGHUP is already ignored, we do not set it, e.g. nohup
		struct sigaction previous;
		if (sigaction(SIGHUP, nullptr, &previous) == 0 && previous.sa_handler != SIG_IGN)
			signal(SIGHUP, signal_handler);

		//Ignoring SIGXFSZ makes the write fail instead, which is reported like a full disk
		signal(SIGXFSZ, SIG_IGN);
		signalStatus = (sig_atomic_t)SignalType::None;
	}
}

bool Helper::receivedSignal()
{
	return getSignalType() != SignalType::None;
}

void Helper::throwExceptionIfReceivedSignal()
{
	if (receivedSignal())
		throw SignalReceivedException("Signal has been received");
}
