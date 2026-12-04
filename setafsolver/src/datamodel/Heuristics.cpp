#include "../../header/datamodel/Heuristics.hpp"
#include "../../header/tools/Helper.hpp"
#include <optional>
#include <algorithm>
#include <cmath>

using namespace std;

Heuristics::Heuristics(HeuristicTypes const& type) : type(type) {};

optional<Heuristics> Heuristics::tryParse(char const* const s)
{	
	//String representations
	static string heuristicTypeNoneString("None");	
	static string heuristicTypeMaxOutDegreeString("MaxOutDegree");
	static string heuristicTypeMinInDegreeString("MinInDegree");
	static string heuristicTypePathLengthPrefixString("PathLength");
	static string heuristicTypePathLengthModifiedPrefixString("PathLengthModified");

	if (!heuristicTypeNoneString.compare(s))
	{
		return Heuristics(HeuristicTypes::None);
	}
	
	if (!heuristicTypeMaxOutDegreeString.compare(s))
	{
		return Heuristics(HeuristicTypes::MaxOutDegree);
	}		

	if (!heuristicTypeMinInDegreeString.compare(s))
	{
		return Heuristics(HeuristicTypes::MinInDegree);
	}			
	
	string input(s);

	if (input.compare(0, heuristicTypePathLengthPrefixString.length(), heuristicTypePathLengthPrefixString) == 0)
	{		
		optional<unsigned short> param = Helper::tryParseUShort(input.substr(heuristicTypePathLengthPrefixString.length()));
		if (param && *param > 0) //A path length of 0 is not allowed
		{
			Heuristics h(HeuristicTypes::PathLength);
			h.heuristicsParameter1 = *param;
			return h;
		}
	}

	if (input.compare(0, heuristicTypePathLengthModifiedPrefixString.length(), heuristicTypePathLengthModifiedPrefixString) == 0)
	{
		optional<unsigned short> param = Helper::tryParseUShort(input.substr(heuristicTypePathLengthModifiedPrefixString.length()));
		if (param && *param > 0) //A path length of 0 is not allowed
		{
			Heuristics h(HeuristicTypes::PathLengthModified);
			h.heuristicsParameter1 = *param;
			return h;
		}
	}
	
	return {};
}

/**
 * {@return a vector that, for each argument, returns all arguments that are involved in some attack directed at the original argument}
 */
vector<vector<Argument*>> computeAttackedBy(Instance& instance)
{
	vector<vector<Argument*>> returnValue(instance.getNumberOfArguments());	
	for (auto [begin, end] = instance.getAttackIterator(); begin != end; begin++)
	{
		auto [memberBegin, memberEnd] = (*begin).getMembersIterator();
		
		auto attackedArgument = Argument::argOf(*memberBegin);
		memberBegin++;

		for (; memberBegin != memberEnd; memberBegin++)
		{
			auto attackingArgument = Argument::argOf(*memberBegin);
			returnValue[attackedArgument->getId()].push_back(attackingArgument);
		}
	}
	return returnValue;
}


/**
 * Computes the path length heuristics value for each argument a, i.e. sum_{i=1}^n d_i^+(a) / 2^i
 */
vector<double> computePathLength(vector<Argument*> const& arguments, unsigned short const& requestedPathLength, vector<vector<Argument*>> const& attackedBy)
{
	vector<double> values(arguments.size(), 0.0);	

	//Idea: one contains the number of paths of length n, the other is used to compute the sum of paths of length n of all attacked arguments and thus the paths of length n + 1 from the current argument	
	vector<vector<double>> helper(2, vector<double>(arguments.size()));

	//Path length 1
	for (ID i = 0; i < arguments.size(); i++)
	{
		helper[0][i] = arguments[i]->getHeuristicsValue() / 2.0;
		values[i] = helper[0][i];
	}

	//Paths length 2...n
	size_t workingIndex = 1, prevResultIndex = 0;
	//Using uint to avoid wrapping over
	for (unsigned int pathLength = 2; pathLength <= requestedPathLength; pathLength++)
	{
		if (Helper::receivedSignal())
			break;

		bool overflow = false;
		fill(helper[workingIndex].begin(), helper[workingIndex].end(), 0.0);

		//For any path of length n for a given argument, there must be some attack from an argument that had a path of length n-1
		//Thus, we add the number of paths of the attacked argument to all arguments that attack it
		for (ID i = 0; i < arguments.size(); i++)
			for (auto& attacker : attackedBy[i])
				helper[workingIndex][attacker->getId()] += helper[prevResultIndex][i];

		//Weight the paths of length n by 1 / 2^n
		for (ID i = 0; i < arguments.size(); i++)
		{
			helper[workingIndex][i] /= 2.0;
			overflow |= isinf(helper[workingIndex][i]);
		}

		//Ignore paths so long they cause overflow
		if (overflow)
			break;

		//Update the heuristics value
		for (ID i = 0; i < arguments.size(); i++)
			values[i] += helper[workingIndex][i];

		//Swap workingIndex and prevResultIndex
		workingIndex = (workingIndex + 1) % 2;
		prevResultIndex = (prevResultIndex + 1) % 2;
	}		

	return values;
}

/**
 * Modifies the path length heuristics value for each argument a by adding sum_{i=1}^n d_i^-(a) / (-2)^i - |{b | (b, a) \in R}| / 2
 */
void computeModifiedPathLength(vector<Argument*> const& arguments, unsigned short const& requestedPathLength, vector<double>& pathLengthValues)
{	
	//Idea: one contains the number of paths of length n, the other is used to compute the sum of paths of length n of attacking arguments and thus the paths of length n + 1 from the current argument	
	vector<vector<double>> helper(2, vector<double>(arguments.size()));

	//Path length 1
	for (ID i = 0; i < arguments.size(); i++)
	{
		helper[0][i] = arguments[i]->getAttackedByCount() / -2.0;
		pathLengthValues[i] += helper[0][i];
	}

	//Paths length 2...n
	size_t workingIndex = 1, prevResultIndex = 0;
	//Using uint to avoid wrapping over
	for (unsigned int pathLength = 2; pathLength <= requestedPathLength; pathLength++)
	{
		if (Helper::receivedSignal())
			break;

		bool overflow = false;
		for (ID i = 0; i < arguments.size(); i++)
		{
			helper[workingIndex][i] = 0;

			//For each argument, add the number of paths with the previous length for each argument that attacks it
			for (auto [begin, end] = arguments[i]->getAttackedByIterator(); begin != end; begin++)
			{
				auto [beginAttackers, endAttackers] = (*begin)->getMembersIterator();
				beginAttackers++; //Skip attacked argument
				for(; beginAttackers != endAttackers; beginAttackers++)
					helper[workingIndex][i] += helper[prevResultIndex][*beginAttackers >> 1];
			}

			//Weight the paths of length n by 1 / (-2)^n
			helper[workingIndex][i] /= -2.0;
			overflow |= isinf(helper[workingIndex][i]);
		}

		//Ignore paths so long they cause overflow
		if (overflow)
			break;

		//Update the heuristics value
		for (ID i = 0; i < arguments.size(); i++)
			pathLengthValues[i] += helper[workingIndex][i];

		//Swap workingIndex and prevResultIndex
		workingIndex = (workingIndex + 1) % 2;
		prevResultIndex = (prevResultIndex + 1) % 2;
	}

	//Add the last term
	for (ID i = 0; i < arguments.size(); i++)
		pathLengthValues[i] -= arguments[i]->getAttackedByCount() / 2.0;
}

vector<Argument*> Heuristics::apply(Instance& instance) const
{
	auto arguments = instance.getArgumentsCopy();		

	//For the pathlength and modified pathlength heuristics
	if (type == HeuristicTypes::PathLength || type == HeuristicTypes::PathLengthModified)
	{
		auto pathLength = heuristicsParameter1;

		//Compute the heuristics
		auto attackedBy = computeAttackedBy(instance);
		auto pathLengthValues = computePathLength(arguments, pathLength, attackedBy);
		if (type == HeuristicTypes::PathLengthModified)
			computeModifiedPathLength(arguments, pathLength, pathLengthValues);

		//Update the heuristics value
		for (ID i = 0; i < arguments.size(); i++)
			arguments[i]->setHeuristicsValue(pathLengthValues[i]);
	}	

	//Project to arguments without a set value.	
	arguments.erase(remove_if(arguments.begin(), arguments.end(), [](Argument* const& argument) { return argument->getValue() != 0; }), arguments.end());

	//Sort the arguments. We use stable sort, as arguments close by in the instance are often related in structured instances. So guessing them in sequence can avoid conflicts.	
	switch (type)
	{
		case HeuristicTypes::None:
			//Nothing to do
			break;		
		case HeuristicTypes::MinInDegree:
			//Sort ascending
			std::stable_sort(arguments.begin(), arguments.end(),
				[&](Argument* const& first, Argument* const& second) { return first->getAttackedByCount() < second->getAttackedByCount(); });
			break;
		case HeuristicTypes::MaxOutDegree:
		case HeuristicTypes::PathLength:
		case HeuristicTypes::PathLengthModified:
			//Sort descending
			std::stable_sort(arguments.begin(), arguments.end(),
				[&](Argument* const& first, Argument* const& second) { return first->getHeuristicsValue() > second->getHeuristicsValue(); });
			break;					
	}	

	//Update the positions
	for (ID i = 0; i < arguments.size(); i++)
		arguments[i]->setPosition(i);

	return arguments;
}

