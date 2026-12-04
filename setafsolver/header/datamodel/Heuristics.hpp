#pragma once
#include <optional>
#include <vector>
#include "Misc.hpp"
#include "Argument.hpp"
#include "Instance.hpp"

using namespace std;

/**
 * Represents a heuristics to be used by the solver
 */
class Heuristics
{
	public: 
		/**
		 * The heuristics supported by the solver
		 */
		enum class HeuristicTypes {None, MaxOutDegree, MinInDegree, PathLength, PathLengthModified };		

		/**
		* {@return An object of Heuristics that represents the provided string or none if the string could not be parsed}
		*/
		static optional<Heuristics> tryParse(char const* const s);

	private:
		/**
		 * The type of heuristics to be used
		 */
		HeuristicTypes type;

		/**
		 * The first heuristics parameter, i.e. the path length for the path length heuristics
		 */
		unsigned short heuristicsParameter1 = 0;

	public:

		/**
		 * Creates a new instance of the Heuristics class with the provided type
		 */
		Heuristics(HeuristicTypes const& type);

		Heuristics(const Heuristics& other) = default;
		Heuristics(Heuristics&& other) = default;
		Heuristics& operator=(const Heuristics& other) = default;
		Heuristics& operator=(Heuristics&& other) = default;

		/**
		 * Applies the heuristics to a given instance
		 * @return returns a vector of all arguments that have not been assigned yet in the order they should be guessed
		 */
		vector<Argument*> apply(Instance& instance) const;
};