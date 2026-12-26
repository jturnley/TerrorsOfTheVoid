#include "Visuals.h"

#include <mutex>
#include <utility>

namespace Terrors::Visuals
{
	namespace
	{
		std::mutex lock;
		Frame      newest;
	}

	void Publish(Frame a_frame)
	{
		// The old description is freed after the lock is released.
		const std::scoped_lock guard(lock);
		std::swap(newest, a_frame);
	}

	Frame Take()
	{
		const std::scoped_lock guard(lock);
		return newest;
	}

	void Clear()
	{
		Publish({});
	}
}
