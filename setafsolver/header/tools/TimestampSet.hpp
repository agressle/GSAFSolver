#pragma once

#include <vector>
#include <cstdint>
#include <cassert>
#include <algorithm>

#include "../datamodel/Misc.hpp"

using namespace std;

/**
 * Stores a set of IDs from 0 to size exclusive that supports O(1) insert, erase, contains and clear.
 *
 * Every ID is associated with a stamp. The set maintains a current stamp that gets incremented by clear(). If the stamp of an ID is not equal to the current stamp, the ID is not contained. If the stamp overflows, all stamps are reset once.
 */
class TimestampSet
{
	private:
		///The stamp of each ID
		vector<uint32_t> stamps;

		///The current stamp. An ID is contained if its stamp is equal to the current stamp. Starts at 1, so a stamp of 0 always signals not contained.
		uint32_t currentStamp = 1;

	public:

		/**
		 * Initializes the vector of IDs from 0 to size exclusive
		 */
		explicit TimestampSet(size_t const& size = 0) : stamps(size, 0) {}

		/**
		 * Resizes the vector of IDs from 0 to size exclusive and resets the current stamp
		 */
		void resize(size_t const& size)
		{
			stamps.assign(size, 0);
			currentStamp = 1;
		}

		/**
		 * Increments the current stamp of the set and handles an overflow if it occurs
		 */
		void clear()
		{
			currentStamp++;
			if (currentStamp == 0) //Overflow: reset all stamps to 0
			{
				std::fill(stamps.begin(), stamps.end(), 0);
				currentStamp = 1;
			}
		}

		/**
		 * Inserts the provided ID
		 * @return True iff the provided ID was not contained before
		 */
		bool insert(ID const& id)
		{
			assert(id < stamps.size());
			if (stamps[id] == currentStamp)
				return false;
			stamps[id] = currentStamp;
			return true;
		}

		/**
		 * Removes the provided ID, if it is contained
		 */
		void erase(ID const& id)
		{
			assert(id < stamps.size());
			stamps[id] = 0;
		}

		/**
		 * {@return True iff the provided ID is contained}
		 */
		bool contains(ID const& id) const
		{
			assert(id < stamps.size());
			return stamps[id] == currentStamp;
		}
};
