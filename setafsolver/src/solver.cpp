#include <cassert>
#include <iostream>
#include <cmath>

#include "../header/tools/Helper.hpp"
#include "../header/Solver.hpp"

template <Semantics::SemanticsType S>
Solver<S>::Solver(Instance& instance, Heuristics const& heuristics, chrono::time_point<chrono::high_resolution_clock>& firstModelTime, unsigned long& modelCount, double& percentageSolved, unsigned long& numberOfModels, bool const& printModels, double const& clForgetPercentage, double const& clGrowthRate, double const& clGrowthIncrement, std::unique_ptr<ofstream>& proofFile) :
	instance(instance),
	heuristics(heuristics),
	firstModelTime(firstModelTime),
	modelCount(modelCount),
	percentageSolved(percentageSolved),
	numberOfModels(numberOfModels),
	printModels(printModels),
	learnedClausesToForgetThreshold(instance.getNumberOfArguments()),
	clForgetPercentage(clForgetPercentage),
	clGrowthRate(clGrowthRate),
	clGrowthIncrement(clGrowthIncrement),
	proofFile(proofFile)
{
	assignedArguments.reserve(instance.getNumberOfArguments());
	helperSetID.resize(instance.getNumberOfArguments());
	helperSetDL.resize(instance.getNumberOfArguments() + 2); //Max DL is the number of arguments + 1 for unassigned arguments and +1 for DL0

	//Used for clause deletions. Stored in the instance to avoid passing it every time
	if (proofFile)
		instance.setDeletionProofFile(proofFile.get());
};

template <Semantics::SemanticsType S>
void Solver<S>::solve()
{
	percentageSolved  = calculate();

	//The final empty clause represents the end of a proof. It must only be written when the entire search is finished and not when it got interrupted
	if (proofFile)
		if (modelCount == 0 && !Helper::receivedSignal())
			*proofFile << "0";
}

template <Semantics::SemanticsType S>
bool Solver<S>::printAssignment()
{
	//Record the first model time 
	if (modelCount == 0)
	{
		firstModelTime = chrono::high_resolution_clock::now();
		instance.setDeletionProofFile(nullptr); //As we already found a model, we will no longer write an UNSAT proof
	}

	modelCount++;

	//Print the model
	if (printModels)
	{
		//The model is assembled in a buffer and written at once
		helperModelBuffer.clear();
		helperModelBuffer += "Model ";
		helperModelBuffer += to_string(modelCount);
		helperModelBuffer += '\n';

		bool isFirst = true;
		for (auto [begin, end] = instance.getArgumentsIterator(); begin != end; begin++)
		{
			auto& argument = *begin;
			assert(argument.getValue() != 0);
			if (argument.getValue() == 1)
			{
				//All arguments except the first are printed with leading " "
				if (!isFirst)
					helperModelBuffer += ' ';
				isFirst = false;
				helperModelBuffer += argument.getName();
			}
		}

		helperModelBuffer += '\n';
		if (fwrite(helperModelBuffer.data(), 1, helperModelBuffer.size(), stdout) != helperModelBuffer.size())
			throw Helper::OutputException("Failed to write a model");
	}

	return numberOfModels == modelCount;
}

template <Semantics::SemanticsType S>
void Solver<S>::checkAndForgetClauses()
{
	auto numberOfLearnedClauses = (double)instance.getNumberOfLearnedClauses();
	if (numberOfLearnedClauses > learnedClausesToForgetThreshold)
	{
		instance.forgetClauses(numberOfLearnedClauses * clForgetPercentage);
		//With the default settings, the threshold grows by a fixed amount per forget cycle. Then, the number of kept clauses grows with the square root of the number of conflicts.
		//With a factor above 1, it would grow in proportion to the number of conflicts and thus the memory in proportion to the runtime
		learnedClausesToForgetThreshold = learnedClausesToForgetThreshold * clGrowthRate + clGrowthIncrement * instance.getNumberOfArguments();
	}
}

template <Semantics::SemanticsType S>
void Solver<S>::checkAndCleanSemanticsWatches()
{
	//For the actual clean up we need to sum up the number of semanticsWatches which takes linear time in the number of arguments
	//Thus, we only do this every SEMANTICS_WATCH_CHECK_INTERVAL call	
	if (++iterationsSinceSemanticsWatchCheck < SEMANTICS_WATCH_CHECK_INTERVAL)
		return;
	iterationsSinceSemanticsWatchCheck = 0;

	assert(propagationStart == assignedArguments.size()); //This function must only be called when all propagations are handled.

	//Sum up the semanticsWatches
	auto [begin, end] = instance.getArgumentsIterator();
	size_t entries = 0;
	for (auto it = begin; it != end; it++)
		entries += it->getSemanticsWatchCount();
		
	if (entries <= semanticsWatchCleanupThreshold)
		return;

	//The number of semantics watches has exceeded the threshold, thus we remove all and re-deploy the required ones
	for (auto it = begin; it != end; it++)
		it->clearSemanticsWatch();

	//Only arguments that are currently assigned need a watch
	entries = 0; //We store the number of semanticsWatches we re-watch and possibly adjust the threshold later.
	for (auto it = begin; it != end; it++)
	{
		auto& argument = *it;
		if constexpr (S == Semantics::stable)
		{
			if (argument.getValue() != -1) //Stable semantics does only watch out arguments
				continue;

			//An argument set out by an attack on it needs no watch
			auto reason = argument.getReason();
			if (reason != nullptr && reason->isAttack() && reason->getAttackedArgument().getId() == argument.getId())
				continue;

			//Re-set the semanticsWatches
			auto index = argument.getWatchedAttackIndex();
			auto& attack = argument.getAttackingClause(index);
			argument.setWatchedAttackedIndex(attack, index);
			entries += attack.getMemberCount() - 1;
		}
		if constexpr (S == Semantics::admissible)
		{
			if (argument.getValue() != 1) //Admissible semantics does only watch in arguments
				continue;

			//Re-set the semanticsWatches
			for (size_t attackIndex = 0; attackIndex < argument.getAttackedByCount(); attackIndex++)
			{
				auto [defeatedIndex, defendingIndex] = argument.getDefenseWatch(attackIndex);
				auto& defendingAttack = Argument::argOf(argument.getAttackingClause(attackIndex).litAt(defeatedIndex))->getAttackingClause(defendingIndex);
				for (size_t k = 1; k < defendingAttack.getMemberCount(); k++)
				{
					auto member = Argument::argOf(defendingAttack.litAt(k));

					//A member that is in and was assigned at DL or earlier cannot be assigned out as long as the current argument stays in. Thus, it needs no watch
					if (member->getValue() == 1 && member->getDl() <= argument.getDl())
						continue;

					member->admissibilityWatchPush(AdmissibilityWatch(argument, attackIndex, defeatedIndex, defendingIndex));
					entries += 1;
				}
			}
		}
	}
	semanticsWatchCleanupThreshold = max(SEMANTICS_WATCH_MIN_THRESHOLD, 4 * entries);
}

template <Semantics::SemanticsType S>
void Solver<S>::writeProofClause(Clause& clause, bool isImplicitClause)
{
	if (modelCount == 0)
	{
		if (isImplicitClause)
			*proofFile << "i ";

		for (auto [beginMember, endMember] = clause.getMembersIterator(); beginMember != endMember; beginMember++)
		{
			if (Argument::signOf(*beginMember) == -1)
				*proofFile << "-";
			*proofFile << (*beginMember >> 1) + 1; //The number of the argument in the instance file. Names of a description file can contain blanks or occur several times
			*proofFile << " ";
		}
		*proofFile << "0\n";
	}
}

template <Semantics::SemanticsType S>
void Solver<S>::setLbd(Clause& clause)
{
	helperSetDL.clear();
	DL const unassignedLevel = instance.getNumberOfArguments() + 1;
	unsigned int lbd = 0;
	for (size_t i = 0; i < clause.getMemberCount(); i++)
		if (helperSetDL.insert(min(Argument::argOf(clause.litAt(i))->getDl(), unassignedLevel)))
			lbd++;
	clause.setLbd(lbd);
}

template <Semantics::SemanticsType S>
bool Solver<S>::isRedundant(Argument& member, uint32_t memberLevels)
{
	if (member.getReason() == nullptr)
		return false;

	//We use DFS to search through all the reasons, marking arguments that are implied to end future searches earlier. If the search fails, we remove its marks again.
	helperVectorStack.clear();
	helperVectorStack.push_back(&member);
	size_t const marksBefore = helperVectorMarked.size();
	while (!helperVectorStack.empty()) //Recursively resolve each argument with its reason
	{
		Argument* const current = helperVectorStack.back();
		helperVectorStack.pop_back();
		Clause* const reason = current->getReason();
		for (size_t i = 0; i < reason->getMemberCount(); i++)
		{
			Argument* const reasonArgument = Argument::argOf(reason->litAt(i));
			if (reasonArgument == current || reasonArgument->getDl() == 0 || helperSetID.contains(reasonArgument->getId()))
				continue; //No further resolving needed, as the argument is the one implied by this reason or implied at DL0 or already marked in helperSetID, i.e. a member of the clause or already found to be implied

			if (reasonArgument->getReason() != nullptr && (memberLevels & (1u << (reasonArgument->getDl() & 31))) != 0) //If there is no reason, it has been guessed. We also limit to the DLs in the mask for performance, possibly skipping further simplifications.
			{
				helperSetID.insert(reasonArgument->getId());
				helperVectorMarked.push_back(reasonArgument->getId());
				helperVectorStack.push_back(reasonArgument);
			}
			else
			{
				for (size_t j = marksBefore; j < helperVectorMarked.size(); j++) //We have landed at an argument that is not implied by the other members or with a DL outside the mask -> reset the marks and finish
					helperSetID.erase(helperVectorMarked[j]);
				helperVectorMarked.resize(marksBefore);
				return false;
			}
		}
	}
	return true;
}

template <Semantics::SemanticsType S>
Clause& Solver<S>::buildImplicitClause(Argument& arg)
{
	auto& clause = instance.getNewLearnedClause(arg.getAttackedByCount() + 1);
	clause.addArgument(arg, 1);

	//Keep track of which arguments we have added so that we don't add them twice
	helperSetID.clear();

	//For each attacking clause, select an argument with the highest dl
	for (auto [begin, end] = arg.getAttackedByIterator(); begin != end; begin++)
	{
		auto& attackingClause = *begin;
		Argument* selectedArgument = nullptr;
		if (!attackingClause->isSelfAttack())
		{
			//Ensure that always a literal at the maxDL has been chosen (to ensure that resolution is possible)
			auto [beginMember, endMember] = attackingClause->getMembersIterator();
			assert(beginMember != endMember);
			beginMember++; //Skip attacked argument (= argument variable)
			for (; beginMember != endMember; beginMember++)
			{
				auto attackingArgument = Argument::argOf(*beginMember);
				if ((selectedArgument == nullptr || attackingArgument->getDl() > selectedArgument->getDl()) && Argument::litValue(*beginMember) == 1)
				{
					selectedArgument = attackingArgument;
					if (selectedArgument->getDl() == currentDl)
						break;
				}
			}

			assert(selectedArgument != nullptr);
			//A member argument that is out at DL0 blocks its attack permanently, thus we skip it, unless we need it for a proof file
			if (selectedArgument->getDl() == 0 && !proofFile)
				continue;
			if (helperSetID.insert(selectedArgument->getId()))
				clause.addArgument(*selectedArgument, selectedArgument->getValue() * -1);
		}
	}

	setLbd(clause);

#ifdef TRACE
	cout << "\tImplicit: " << clause.getId() << " {";
	clause.printTrace();
	cout << "}" << endl;
#endif // TRACE

	if (proofFile)
		writeProofClause(clause, true);


	return clause;
}

template <Semantics::SemanticsType S>
Clause& Solver<S>::buildImplicitClauseAdmissibility(Argument& arg, Clause& undefeated_clause)
{
	//Build an implicit clause based on a high DL argument from every attack
	auto& clause = instance.getNewLearnedClause(undefeated_clause.getMemberCount() + 1); //Estimate, as we do not know the exact size and we do not compute it here
	clause.addArgument(arg, -1);

	//Keep track of which arguments we have added so that we don't add them twice
	helperSetID.clear();

	//For each member in the attack, look at all attacks directed at it and select an argument with the highest dl	
	auto [att_member_begin, att_member_end] = undefeated_clause.getMembersIterator();
	assert(att_member_begin != att_member_end);	
	att_member_begin++; //Skip attacked argument (= argument variable)			

	for (; att_member_begin != att_member_end; att_member_begin++)
	{
		auto& att_member = *Argument::argOf(*att_member_begin);
		for (auto [att_begin, att_end] = att_member.getAttackedByIterator(); att_begin != att_end; att_begin++)
		{
			auto& attackingClause = *att_begin;
			if (attackingClause->isSelfAttack()) continue; //Self attacks can never fire
			
			Argument* selectedArgument = nullptr;
			//Ensure that always a literal at the maxDL has been chosen (to ensure that resolution is possible)
			auto [beginMember, endMember] = attackingClause->getMembersIterator();
			assert(beginMember != endMember);
			beginMember++; //Skip attacked argument
			for (; beginMember != endMember; beginMember++)
			{
				auto attackingArgument = Argument::argOf(*beginMember);
				if ((selectedArgument == nullptr || attackingArgument->getDl() > selectedArgument->getDl()) && Argument::litValue(*beginMember) == 1)
				{
					selectedArgument = attackingArgument;
					if (selectedArgument->getDl() == currentDl)
						break;
				}
			}

			assert(selectedArgument != nullptr);
			//A member argument that is out at DL0 blocks its attack permanently, thus we skip it, unless we need it for a proof file
			if (selectedArgument->getDl() == 0 && !proofFile)
				continue;
			if (helperSetID.insert(selectedArgument->getId()))
				clause.addArgument(*selectedArgument, selectedArgument->getValue() * -1);
		}										
	}

	setLbd(clause);

#ifdef TRACE
	cout << "\tImplicit: " << clause.getId() << " {";
	clause.printTrace();
	cout << "}" << endl;
#endif // TRACE

	if (proofFile)
		writeProofClause(clause, true);

	return clause;

}

template <Semantics::SemanticsType S>
Clause* Solver<S>::recomputeWatchedAttack(Argument& arg, size_t* const forAttackIndex)
{
	//Note that we don't care if the watched attack index of the argument is still 0 due to initial assignment.
	//In this case, we will set it here anyway or backtrack
	//Otherwise, this attack will not be used again anyway as this method has been called exactly because this attack is no longer valid

	//Nothing to do if the argument is not currently out
	if (arg.getValue() != -1)
		return nullptr;

	if (arg.getAttackedByCount() == 0)
		return &buildImplicitClause(arg);

	auto index = arg.getWatchedAttackIndex();

	//Check all the attacks, starting with the old one (or +1 if it is the one we are called for) and wrap around
	if (forAttackIndex != nullptr)
	{
		//If the argument is no longer out or the watch is no longer relevant, we got nothing to do
		if (index != *forAttackIndex)
			return nullptr;

		//Otherwise, no point in checking the attack again, as this method has been called because it is blocked
		index += 1;
		if (index == arg.getAttackedByCount())
			index = 0;
	}

	do
	{
		//An attack stays blocked as long as the blocker stays out. Thus, we check it first.
		auto blocker = arg.getAttackBlocker(index);
		if (blocker == nullptr || blocker->getValue() != -1)
		{
			auto& attack = arg.getAttackingClause(index);
			if (!attack.isSelfAttack()) //Self attacks can never fire without causing a conflict
			{
				blocker = attack.getBlockingMember();
				if (blocker == nullptr)
				{
					arg.setWatchedAttackedIndex(attack, index);
					return nullptr;
				}
				arg.setAttackBlocker(index, blocker);
			}
		}

		index++;
		if (index == arg.getAttackedByCount())
			index = 0;
	} while (index != arg.getWatchedAttackIndex());

	//We did not find any valid witness -> build and return implicit clause
	return &buildImplicitClause(arg);
}

template <Semantics::SemanticsType S>
Clause* Solver<S>::recomputeAdmissibilityWatches(Argument& arg, AdmissibilityWatch* previousWatch) {

	if (arg.getValue() != 1) //Possible if argument has been flipped or unset later
		return nullptr;

	size_t attFrom = 0, attTo = arg.getAttackedByCount();
	if (previousWatch) //We recompute the watch because the watched argument was set out
	{
		auto [wa, ws] = arg.getDefenseWatch(previousWatch->attack); 
		if (wa != previousWatch->attack_arg || ws != previousWatch->defeating_attack) //The watched attack has been replaced already. We can discard the stale watch
			return nullptr;
		
		attFrom = previousWatch->attack; //Reevaluate this attack
		attTo = attFrom + 1;
	}

	for (size_t att_index = attFrom; att_index < attTo; att_index++)
	{
		//Try to defeat att

		auto& att = arg.getAttackingClause(att_index);
		bool found = false;

		for (size_t att_arg_index = 1; att_arg_index < att.getMemberCount() && !found; att_arg_index++) //Until we found an attack defeating att, check every member argument
		{
			auto att_arg = Argument::argOf(att.litAt(att_arg_index));
			
			//Check the attacks targeting att_arg and see if one fires. We start the search at the hint, i.e. the one not blocked last time we checked, if one exists and wrap around if needed
			size_t const att_supp_count = att_arg->getAttackedByCount();
			size_t att_supp_index = att_arg->getDefeatingAttackHint();
			for (size_t checked = 0; checked < att_supp_count; checked++, att_supp_index = att_supp_index + 1 == att_supp_count ? 0 : att_supp_index + 1)
			{
				//An attack stays blocked as long as the blocker stays out. Thus, we check it first.

				auto blocker = att_arg->getAttackBlocker(att_supp_index);
				if (blocker != nullptr && blocker->getValue() == -1)
					continue;

				auto& att_supp = att_arg->getAttackingClause(att_supp_index);
				if (att_supp.isSelfAttack()) //Self attacks can never fire without causing a conflict
					continue;

				blocker = att_supp.getBlockingMember();
				if (blocker != nullptr)
				{
					att_arg->setAttackBlocker(att_supp_index, blocker);
					continue;
				}

				arg.setDefenseWatch(att_index, att_arg_index, att_supp_index);
				att_arg->setDefeatingAttackHint(att_supp_index);
								
				for (size_t k = 1; k < att_supp.getMemberCount(); k++)
				{
					auto member = Argument::argOf(att_supp.litAt(k));

					//A member that is in and was assigned at DL or earlier cannot be assigned out as long as the current argument stays in. Thus, it needs no watch
					if (member->getValue() == 1 && member->getDl() <= arg.getDl())
						continue;

					member->admissibilityWatchPush(AdmissibilityWatch(arg, att_index, att_arg_index, att_supp_index));
				}

				found = true;
				break;
			}
		}
		if (!found)
			return &buildImplicitClauseAdmissibility(arg, att);
	}

	return nullptr;
}	

template <Semantics::SemanticsType S>
Clause* Solver<S>::checkClause(Clause& clause, Argument* argument)
{
	//Unit clauses are self attacks and should have been handled at dl 0 and thus should never occur here
	assert(clause.getMemberCount() > 1 || !clause.isAttack());

	//A forgotten clause should have been removed from all watchedIn lists. Thus, we should never get here for a forgotten clause	
	assert(!clause.isForgotten());

	//See which watch we have to verify
	size_t watch = clause.getFirstWatch();
	size_t other = clause.getSecondWatch();
	if (argument != nullptr && argument != Argument::argOf(clause.litAt(watch)))
	{
		watch = clause.getSecondWatch();
		other = clause.getFirstWatch();
	}

	size_t start = watch;
	//Check and update watches
	while (true)
	{
		if (watch != other) //Skip if we are at the other watch
		{
			if (Argument::litValue(clause.litAt(watch)) != -1)
				break; //We found our new argument to watch. It either already satisfies the clause or could do it later on
		}

		//Increment watch and wrap around if we hit the end
		watch++;
		if (watch == clause.getMemberCount())
			watch = 0;

		if (watch == start)
		{
			//All members except for the other index are conflicting -> assert other index. The consequences are propagated later by propagate.
			Lit const otherMember = clause.litAt(other);
			return assign(*Argument::argOf(otherMember), Argument::signOf(otherMember), &clause);
		}
	}

	//Update the watches of the clause if necessary
	clause.setWatch(start == clause.getFirstWatch(), watch);

	//If we checked the clause for a specific argument, we can end. Otherwise we need to check the other watch too
	if (argument != nullptr)
		return nullptr;

	//Otherwise we need to check the other argument too
	return checkClause(clause, Argument::argOf(clause.litAt(other)));
}

template <Semantics::SemanticsType S>
Clause* Solver<S>::assign(Argument& argument, Sign value, Clause* reason)
{
	//If the argument already has a value set at a lower or equal decision level, we return the clause as conflicting
	if (argument.getDl() <= currentDl)
	{
		if (argument.getValue() == value)
			return nullptr;

		assert(reason != nullptr || currentDl == 0); //We would not have guessed a conflicting assignment
		return reason;
	}

	//Do the assignment and add the argument to the propagation queue
	assignedArguments.push_back(&argument);
	argument.setValue(value, currentDl, reason);
	return nullptr;
}

template <Semantics::SemanticsType S>
Clause* Solver<S>::propagate()
{
	while (propagationStart < assignedArguments.size())
	{
		auto result = propagateArgument(*assignedArguments[propagationStart]);
		if (result != nullptr)
			return result; //We do not increment here. If the assignment of the argument is not undone by backtracking, it is propagated again

		propagationStart++;
	}

	return nullptr;
}

template <Semantics::SemanticsType S>
Clause* Solver<S>::setAndPropagate(Argument& argument, Sign value, Clause* reason)
{
	auto result = assign(argument, value, reason);
	if (result != nullptr)
		return result;

	return propagate();
}

template <Semantics::SemanticsType S>
Clause* Solver<S>::propagateArgument(Argument& argument)
{
	Sign const value = argument.getValue();
	Clause* const reason = argument.getReason();

	//We check all the clauses in which the argument is watched with the opposite sign	
	Sign const invertedSign = -value;

	//We compact the list during traversal. Entries that we do not want any more will just not be added again, efficiently removing them.	
	auto& list = argument.getWatchedInList(invertedSign);
	Watch* const listBegin = list.data();
	Watch* const listEnd = listBegin + list.size();
	Watch* read = listBegin; //The position in the list we are currently reading from
	Watch* write = listBegin; //The position in the list we are currently writing to. Everything at or after it will be erased after the loop.
	Clause* conflict = nullptr; //A conflicting clause if one has been created
	Sign const* const litValues = Argument::litValues(); //As the table never moves, we load the address only once and keep it in a local variable
	ID const argumentId = argument.getId();
	while (read != listEnd)
	{
		//If the blocker is true, the clause is already satisfied. In this case we skip the full check.	We only move it if an element before it has been removed
		if (litValues[read->blocker] == 1)
		{
			if (write != read)
				*write = *read;
			write++;
			read++;
			continue;
		}

		Watch watch = *read++;
		auto& clause = *watch.clause;

		//A clause that has been forgotten should have been removed from all watchedIn lists		
		assert(!clause.isForgotten());

		//(Self) attacks that only consist of one element should have been assigned at DL 0 and should never appear here		
		assert(clause.getMemberCount() > 1 || !clause.isAttack());

		Lit const* const lits = clause.litData();
		bool const isFirst = (lits[clause.getFirstWatch()] >> 1) == argumentId;
		size_t const watchIndex = isFirst ? clause.getFirstWatch() : clause.getSecondWatch();
		size_t const otherIndex = isFirst ? clause.getSecondWatch() : clause.getFirstWatch();
		Lit const other = lits[otherIndex];

		//If the other argument is already true, this clause is satisfied. We then use it as blocker to make future checks quicker and keep the watches
		if (litValues[other] == 1)
		{
			watch.blocker = other;
			*write++ = watch;
			continue;
		}

		//Try to find a new watch, i.e. an argument that could make this clause satisfied. Starting at the current watch and wrapping around.		
		size_t const memberCount = clause.getMemberCount();
		size_t newIndex = watchIndex;
		bool found = false;
		for (size_t checked = 1; checked < memberCount; checked++)
		{
			if (++newIndex == memberCount) //Wrap around
				newIndex = 0;
			if (newIndex == otherIndex) //Skip the other watch
				continue;

			if (litValues[lits[newIndex]] != -1)
			{
				found = true;
				break;
			}
		}

		//If we found a suitable argument we use it as new watch. We do not increment write, as we want to erase the current watch.		
		if (found)
		{
			clause.moveWatch(isFirst, newIndex);
			continue;
		}

		//We failed to find another argument. Thus, the other watched argument is asserted. Consequences are propagated later by the next call of propagate.
		conflict = assign(*Argument::argOf(other), Argument::signOf(other), &clause);
		watch.blocker = other;
		*write++ = watch;
		if (conflict != nullptr)
		{
			//We keep the entries that we did not check yet
			while (read != listEnd)
				*write++ = *read++;
			break;
		}
	}

	//Erase everything after the current write, as everything we still need has been pulled forward thereby compacting the list
	list.erase(list.begin() + (write - listBegin), list.end());

	if (conflict != nullptr)
		return conflict;

	if constexpr (S == Semantics::stable) 
	{
		//If this argument is set in, we don't need to check stability
		if (value == 1)
			return nullptr;

		//If we are here, value must be -1, thus we need to check stability
		//Check all arguments for which this argument was used as guarantee for stability, as this argument is out and the resulting attack is blocked
		while (!argument.stabilityWatchIsEmpty())
		{
			auto [stabilityArgument, index] = argument.stabilityWatchPop();
			auto result = recomputeWatchedAttack(stabilityArgument, &index);
			if (result != nullptr)
			{
				argument.stabilityWatchPush(stabilityArgument, index);
				return result;
			}
		}

		//Check stability of this argument and return
		if (reason == nullptr || !reason->isAttack() || reason->getAttackedArgument().getId() != argument.getId())
			return recomputeWatchedAttack(argument, nullptr); //We either got no reason for the set of this argument or it is either not an attack or is not attacking the given argument (just asserting somewhere else within the clause), thus we need to check stability

		//The reason to set this argument was an attack directed at the argument, thus stability is guaranteed
		return nullptr;
	}
	if constexpr (S == Semantics::admissible)
	{
		//We need to reevaluate all the admissibility watches that this argument has been used in
		if (value == -1)
			while (!argument.admissibilityWatchIsEmpty())
			{
				auto watch = argument.admissibilityWatchPop();
				auto result = recomputeAdmissibilityWatches(watch.argument, &watch);
				if (result != nullptr)
				{
					argument.admissibilityWatchPush(watch);
					return result;
				}
			}

		//If this argument is set in, we also set up the admissibility watches for this argument
		if (value == 1)
			return recomputeAdmissibilityWatches(argument, nullptr);

		return nullptr;
	}
}

template <Semantics::SemanticsType S>
Clause* Solver<S>::resolveConflictAndUpdateDL(Clause& conflictingClause, Argument** uipArgument)
{
	//Flipping caused conflict -> we do not analyse
	if (currentDl == backjumpingBound)
	{
		if (currentDl == 0)
			return nullptr; //No further backtracking possible

		currentDl -= 1;
		backjumpingBound = currentDl;
		*uipArgument = nullptr;
		return &conflictingClause;
	}

	//Increase the activity of all arguments involved in the conflict to increase their priority in the guessing order
	for (auto [start, end] = conflictingClause.getMembersIterator(); start != end; start++)
		bumpActivity(*Argument::argOf(*start));

	//Find the second highest of the members of the clause
	auto [begin, end] = conflictingClause.getMembersIterator();
	*uipArgument = Argument::argOf(*begin);
	DL highestDl = (*uipArgument)->getDl();
	DL secondHighestDl = numeric_limits<DL>::max();
	ID atMaxDL = 1;
	begin++;
	for (; begin != end; begin++)
	{
		auto argument = Argument::argOf(*begin);
		auto dl = argument->getDl();
		if (dl > highestDl)
		{
			*uipArgument = argument;
			secondHighestDl = highestDl;
			highestDl = dl;
			atMaxDL = 1;
		}
		else
		{
			if (dl == highestDl)
			{
				atMaxDL++;
				if (argument->getReason() != nullptr)
					*uipArgument = argument;
			}
			else
			{
				if (secondHighestDl == numeric_limits<DL>::max() || dl > secondHighestDl)
					secondHighestDl = dl;
			}
		}
	}

	//The highest dl in the clause is 0, thus we cannot backtrack any further
	if (highestDl == 0)
		return nullptr;

	//All members are the highest DL, thus there is no second highest DL. Therefore, jump back to backjumpingBound
	if (secondHighestDl > highestDl)
	{
		secondHighestDl = 0;
	}

	//The conflicting clause is already asserting
	if (atMaxDL == 1)
	{
		currentDl = max(backjumpingBound, secondHighestDl);
		return &conflictingClause;
	}

	//Resolve the conflicting clause using 1-UIP, i.e. resolve with the reason of its member at the highest DL until only one is left
	//Resolution is done in reverse order to assignment, i.e. the last assigned literal first.	

	//As assignments at DL 0 cannot be undone, a member that is assigned at DL 0 cannot change for the rest of the search and thus is not needed in the learned clause
	//A verifier that uses BCP should be fine with that.
	//helperSetID is used to store all members below the highest DL that we come across. Used for minimization later.
	helperVectorLearnedMembers.clear(); //Reset the helper to keep track of the members of the learned clause below the highest dl
	helperSetID.clear(); //Reset the helper to keep track of the arguments that have already been resolved to avoid duplication
	size_t openAtHighestDl = 0; //The number of arguments at the highest dl that still need to be resolved

	for (auto [memberCount, i] = tuple{ conflictingClause.getMemberCount(), (size_t)0 }; i < memberCount; i++)
	{
		Lit const member = conflictingClause.litAt(i);
		auto argument = Argument::argOf(member);
		[[maybe_unused]] auto wasInserted = helperSetID.insert(member >> 1);
		assert(wasInserted); //No duplicate arguments should be possible here
		if (argument->getDl() == highestDl)
			openAtHighestDl++;
		else if (argument->getDl() != 0)
			helperVectorLearnedMembers.push_back(member);
	}
	assert(openAtHighestDl == atMaxDL);

	size_t assignmentIndex = assignedArguments.size();
	Argument* uip = nullptr;
	while (true)
	{
		//Find the most recently assigned argument that still needs resolving. Using the fact that the assignment vector is sorted by dl find one at the highest DL.
		//There must be one due to the check before the loop and the break after
		Argument* argument;
		do
		{
			assert(assignmentIndex > 0);
			argument = assignedArguments[--assignmentIndex];
		} while (!helperSetID.contains(argument->getId()));
		assert(argument->getDl() == highestDl);

		openAtHighestDl--;
		if (openAtHighestDl == 0)
		{
			uip = argument; //If there is only one argument left, it is our first UIP candidate
			break;
		}

		auto reason = argument->getReason();
		if (reason == nullptr)
		{
			//We have an argument at the highest DL without a reason and there is also at least one more, due to the check before.
			//This is only possible on DL that contained flipped decisions (dl <= backjumpingBound).
			//Thus, there is no UIP and the fall back to flipping of the current DL
			currentDl -= 1;
			backjumpingBound = currentDl;
			*uipArgument = nullptr;
			return &conflictingClause;
		}

		//Resolve the argument with the member of its reason
		for (auto [memberCount, i] = pair(reason->getMemberCount(), (size_t)0); i < memberCount; i++)
		{
			Lit const reasonMember = reason->litAt(i);
			auto reasonArgument = Argument::argOf(reasonMember);
			if (reasonArgument != argument && helperSetID.insert(reasonMember >> 1))
			{
				bumpActivity(*reasonArgument); //We also bump the activity of the argument we resolve with, as it is also indirectly involved in the conflict
				if (reasonArgument->getDl() == highestDl)
					openAtHighestDl++;
				else
				{
					assert(reasonArgument->getDl() < highestDl);
					if (reasonArgument->getDl() != 0)
						helperVectorLearnedMembers.push_back(reasonMember);
				}
			}
		}
	}
	*uipArgument = uip;
	Sign const uipSign = uip->getValue() * -1; //All members of the resolving clause are false

	//If a member is implied by the other members, i.e. each chain of reasons from it ends in other members or in assignments at DL 0, we do not need to keep it and thus can minimize the learned clause
	uint32_t memberLevels = 0;
	for (auto member : helperVectorLearnedMembers)
		memberLevels |= 1u << (Argument::argOf(member)->getDl() & 31);
	helperVectorMarked.clear();
	size_t keptCount = 0;
	for (auto member : helperVectorLearnedMembers)
		if (!isRedundant(*Argument::argOf(member), memberLevels))
			helperVectorLearnedMembers[keptCount++] = member;
	helperVectorLearnedMembers.resize(keptCount);

	//Find a member with the second highest DL beside our 1-UIP. We will use it as second watch.
	size_t secondHighestIndex = 0;
	secondHighestDl = 0;
	for (size_t i = 0; i < helperVectorLearnedMembers.size(); i++)
	{
		auto dl = Argument::argOf(helperVectorLearnedMembers[i])->getDl();
		if (i == 0 || dl > secondHighestDl)
		{
			secondHighestIndex = i;
			secondHighestDl = dl;
		}
	}

	//Build the learned clause. 
	//We want the 1-UIP argument and the second highest one to be watched (if one exists), thus we add them first.
	//After backjumping, our 1-UIP will be asserting. The second watch will be false, but it will be unassigned first by any further backtracking
	auto& learnedClause = instance.getNewLearnedClause(helperVectorLearnedMembers.size() + 1);
	learnedClause.addArgument(*uip, uipSign);
	if (!helperVectorLearnedMembers.empty())
	{
		Lit const second = helperVectorLearnedMembers[secondHighestIndex];
		learnedClause.addArgument(*Argument::argOf(second), Argument::signOf(second));
		for (size_t i = 0; i < helperVectorLearnedMembers.size(); i++) //Add the remaining members. We skip the secondHighestIndex in the loop.
		{
			if (i == secondHighestIndex)
				continue;
			Lit const member = helperVectorLearnedMembers[i];
			learnedClause.addArgument(*Argument::argOf(member), Argument::signOf(member));
		}
	}

	setLbd(learnedClause);

	decayActivities(); //We reduce the activity of all arguments to ensure that the most recent stay at the top

	//Backtrack to the second highest dl in the resulting clause or 0 if we only have 1 argument
	currentDl = max(backjumpingBound, secondHighestDl);

#ifdef TRACE
	cout << "\tLearned: " << learnedClause.getId() << " {";
	learnedClause.printTrace();
	cout << "}" << endl;
#endif // TRACE

	if (proofFile)
		writeProofClause(learnedClause, false);

	return &learnedClause;
}


template <Semantics::SemanticsType S>
bool Solver<S>::backtrackForClause(Clause& conflictingClause)
{
	auto clause = &conflictingClause;
	Argument* resultingArgument = nullptr;
	Sign oldSign = 1;
	DL prevDL;

	//After backtracking, should the assignment cause another conflict, we resolve the new one first and check the current clause again.	
	//Stores the clauses that need rechecking.
	helperVectorPendingClauses.clear();

	while (true)
	{
		if (clause == nullptr)
		{
			//The current conflict is resolved. Check the stored clauses next if there are some.			
			if (helperVectorPendingClauses.empty())
				return true;

			auto pendingClause = helperVectorPendingClauses.back();
			helperVectorPendingClauses.pop_back();
			clause = checkClause(*pendingClause, nullptr);
			if (clause == nullptr)
				clause = propagate();
			continue;
		}

		prevDL = currentDl;
		clause = resolveConflictAndUpdateDL(*clause, &resultingArgument);
		if (clause == nullptr)
			return false; //Resolving the conflict would go beyond dl 0, thus we are finished

		if (prevDL != currentDl)
		{
			Clause* reason;
			if (resultingArgument == nullptr)
			{
				//Need to flip decision literal
				resultingArgument = backtrackToCurrentDL(oldSign, false);
				reason = nullptr;
			}
			else
			{
				//Need to flip UIP literal
				oldSign = resultingArgument->getValue();
				Sign tmpSign; //Throw away
				backtrackToCurrentDL(tmpSign, true);
				reason = clause;
			}

			auto conflict = setAndPropagate(*resultingArgument, oldSign * -1, reason);
			if (conflict != nullptr)
			{
				//Resolve the new conflict first
				helperVectorPendingClauses.push_back(clause);
				clause = conflict;
				continue;
			}
		}

		//Check if we need another iteration
		clause = checkClause(*clause, nullptr);
		if (clause == nullptr)
			clause = propagate();
	}
}

template <Semantics::SemanticsType S>
Argument* Solver<S>::backtrackToCurrentDL(Sign& oldSign, bool reinsertDecision)
{
#ifdef TRACE		
	cout << "\tBacktrack to dl " << currentDl << endl;
#endif // TRACE

	assert(!assignedArguments.empty());

	//Undo all guesses until we reach the decision literal for the destination dl		
	Argument* argument = nullptr;
	bool percentageRecorded = false;
	while (!assignedArguments.empty() && assignedArguments.back()->getDl() > currentDl)
	{
		//The previously unassigned argument was not the last one and thus not the returned decision.
		//Therefore, we need to guess it again later, so we add it to the heap
		if (argument != nullptr && argument->getPosition() == NOT_IN_HEAP)
			heapInsert(*argument);

		argument = assignedArguments.back();
		oldSign = argument->getValue();

		//If we unassign an argument, the solved percentage could drop. To avoid this, we store the percentage before the first unassign of an argument that accounts for that
		if (!percentageRecorded && assignedArguments.size() <= searchStartTrailSize + PERCENTAGE_SOLVED_POSITIONS && oldSign == -1)
		{
			percentageSolvedMax = max(percentageSolvedMax, calculatePercentageSolved());
			percentageRecorded = true;
		}

		argument->reset(instance);
		assignedArguments.pop_back();
	}

	//The last unassigned argument is the decision of the lowest undone DL that we return.
	//If it will be assigned again right away, we do not need to add it to the heap
	if (argument != nullptr && reinsertDecision && argument->getPosition() == NOT_IN_HEAP)
		heapInsert(*argument);

	//Remove arguments with undone assignments from the propagation list	
	propagationStart = min(propagationStart, assignedArguments.size());

	return argument;
}


template <Semantics::SemanticsType S>
bool Solver<S>::computeGrounded()
{
	//Contains, for each attack, either Nothing if the attack is blocked (= some supporting argument is set to -1) or the number of supporting arguments that are not yet set to 1 and the attack argument
	vector<pair<optional<size_t>, Argument*>> attacks;
	attacks.reserve(instance.getNumberOfAttacks());
	//For each argument by ID, contains all attacks in which this argument is in the support
	vector<vector<Clause*>> containedInAsAttacker(instance.getNumberOfArguments());
	//For each argument, contains the number of not-blocked attacks directed at it
	vector<size_t> incomingAttacksCount(instance.getNumberOfArguments(), 0);

	//Fill the attacks and containedInAsAttacker vectors
	for (auto [begin, end] = instance.getAttackIterator(); begin != end; begin++)
	{
		auto attack = &*begin;
		size_t count = 0;
		bool isBlocked = false;

		auto [beginMember, endMember] = attack->getMembersIterator();
		beginMember++; //We don't want the attacked argument

		for (; beginMember != endMember; beginMember++)
		{
			auto argument = Argument::argOf(*beginMember);
			containedInAsAttacker[argument->getId()].push_back(attack);
			if (!isBlocked)
			{
				switch (argument->getValue())
				{
				case -1:
					isBlocked = true;
					break;
				case 0:
					count++;
					break;
				default:
					//Nothing
					break;
				}
			}
		}

		if (isBlocked)
			attacks.emplace_back(optional<size_t>(), &attack->getAttackedArgument());
		else
		{
			incomingAttacksCount[attack->getAttackedArgument().getId()]++;
			attacks.emplace_back(optional(count), &attack->getAttackedArgument());
		}
	}

	//The arguments that we need to assign, with either the reason why we must set them -1 or nullptr if we need to set them 1
	vector<tuple<Argument*, Clause*>> argsToDo;

	//All arguments that have no incoming attack must be in
	for (size_t i = 0; i < incomingAttacksCount.size(); i++)
		if (incomingAttacksCount[i] == 0)
			argsToDo.emplace_back(&instance.getArgument(i), nullptr);

	//All arguments with an incoming attack with all attackers in must be out
	for (size_t i = 0; i < attacks.size(); i++)
	{
		auto& [count, argument] = attacks[i];
		if (count.has_value() && *count == 0)
			argsToDo.emplace_back(argument, &instance.getAttack(i));
	}

	//Do the assignments
	while (!argsToDo.empty())
	{
		auto [argument, reason] = argsToDo.back();
		argsToDo.pop_back();

		Sign sign = reason == nullptr ? 1 : -1;

		//An argument that was required in was not counted as open before. Thus, we do not need to update the attacks for it.		
		bool const wasAlreadyIn = sign == 1 && argument->getValue() == 1;

		if constexpr (S == Semantics::stable)
		{
			//For stable, an argument that is included here is justified by its stable implicit clause. Required for correct proofs
			if (proofFile)
				if (sign == 1 && argument->getValue() == 0)
					reason = &buildImplicitClause(*argument);

			if (setAndPropagate(*argument, sign, reason) != nullptr)
				return false; //Assignment caused a conflict
		}
		else
		{
			//For admissible, only an argument attacked by the grounded extension is set out. However, we do this without a reason, as no attack for it is unit. As assign will then not report any conflict, we check for an argument that is required in here
			if (sign == -1 && (argument->getValue() == 1 || setAndPropagate(*argument, -1, nullptr) != nullptr))
				return false;
		}

		if (wasAlreadyIn)
			continue;

		//Check all attacks that contain the argument
		for (auto& attack : containedInAsAttacker[argument->getId()])
		{
			auto& [count, attackedArgument] = attacks[attack->getId()];
			//if the attack is already blocked, we are done
			if (count.has_value())
			{
				if (sign == -1)
				{
					//If we assigned the arg to -1, we need to block the attack
					count.reset();
					if (--incomingAttacksCount[attackedArgument->getId()] == 0) //Decrement as the current attack is now blocked									
						argsToDo.emplace_back(attackedArgument, nullptr); 	//This was the last not blocked attack on the attackedArgument, it must be in					
				}
				else
				{
					//If we assign the arg to 1 and this causes the attack not set counter to go to 0, the attacked argument is out
					if (--(*count) == 0)
						argsToDo.emplace_back(attackedArgument, attack);
				}
			}
		}
	}

	return true;
}

template <Semantics::SemanticsType S>
bool Solver<S>::addStabilityClauses()
{
	vector<Clause*> attacks; //All attacks that are not blocked at DL0 and target the current argument
	vector<Argument*> blockers; //An argument that is set out for every attack blocked at DL0 targeting the current argument
	vector<size_t> choice; //For every attack the member we currently work with
	vector<Argument*> members;
	for (auto [begin, end] = instance.getArgumentsIterator(); begin != end; begin++)
	{
		auto& argument = *begin;
		if (argument.getValue() == 1)
			continue; //As the argument itself is contained in every implicit clause, they are all satisfied

		//We collect and count all the attacks targeting the current argument that could still fire, excluding self attacks as they are never conflict-free
		attacks.clear();
		blockers.clear();
		size_t count = 1;
		for (auto [attackBegin, attackEnd] = argument.getAttackedByIterator(); attackBegin != attackEnd && count <= STABILITY_CLAUSE_LIMIT; attackBegin++)
		{
			auto& attack = **attackBegin;
			if (attack.isSelfAttack())
				continue; //Skip self-attacks due to conflict-freeness

			if (auto blocker = attack.getBlockingMember())
			{
				blockers.push_back(blocker);
				continue;
			}
			attacks.push_back(&attack);
			count *= attack.getMemberCount() - 1;
		}
		if (count > STABILITY_CLAUSE_LIMIT)
			continue; //There are too many implicit clauses, we do not build that at the start but instead on-demand

		//The number of implicit clauses is at most our limit -> we build them now, pruned from DL 0 arguments
		choice.assign(attacks.size(), 1); //We need a member for every attack, starting at the 1 for every attack (as 0 is the current argument)
		while (true)
		{
			//Build the implicit clause for the current choice.
			//If we already have an in member at DL 0 the clause is already satisfied, so we skip it.

			bool satisfied = false; //An in argument would have been skipped above
			members.clear();
			helperSetID.clear(); //We add every argument only once
			if (argument.getValue() == 0) //If the argument is already out at DL 0, we prune it to get smaller clauses
				members.push_back(&argument);

			//As long as the resulting implicit clause is not already satisfied, we add the members
			for (size_t i = 0; i < attacks.size() && !satisfied; i++)
			{
				auto member = Argument::argOf(attacks[i]->litAt(choice[i]));
				if (member->getValue() == 1)
					satisfied = true;
				else if (member->getValue() == 0 && helperSetID.insert(member->getId())) //We do not include members that are already out at DL 0
					members.push_back(member);
			}

			if (!satisfied) //Clause is not satisfied at DL 0, so we write it to the proof file (full) and to the instance as permanent clause (pruned)
			{
				//For the proof we write the full clause, i.e. including members at DL 0
				if (proofFile)
				{
					*proofFile << "i " << argument.getId() + 1 << " ";
					helperSetID.clear();
					helperSetID.insert(argument.getId());
					for (size_t i = 0; i < attacks.size(); i++)
					{
						auto member = Argument::argOf(attacks[i]->litAt(choice[i]));
						if (helperSetID.insert(member->getId()))
							*proofFile << member->getId() + 1 << " ";
					}
					for (auto blocker : blockers)
						if (helperSetID.insert(blocker->getId()))
							*proofFile << blocker->getId() + 1 << " ";
					*proofFile << "0\n";
				}

				if (members.empty())
					return false;
				if (members.size() == 1) //All other members of this clause are already set out at DL 0, so we can already propagate the one remaining
				{
					if (setAndPropagate(*members[0], 1, nullptr) != nullptr)
						return false;
				}
				else
				{
					//We add the learned (pruned) clause as permanent clause to the instance
					auto& clause = instance.getNewPermanentClause(members.size());
					for (auto member : members)
						clause.addArgument(*member, 1);
				}
			}

			//Next choice. We start at the first attack, iterate through all members and then wrap to the next if possible
			size_t i = 0;
			for (; i < attacks.size(); i++)
			{
				if (++choice[i] < attacks[i]->getMemberCount())
					break; //The current attack has another member -> build with that
				choice[i] = 1; //The current attack has no further member -> use the next
			}
			if (i == attacks.size()) //We have exhausted all attacks
				break;
		}
	}
	return true;
}

template <Semantics::SemanticsType S>
bool Solver<S>::doAssignment(Argument& argument, Sign sign, Clause* reason)
{
	auto result = setAndPropagate(argument, sign, reason);
	if (result == nullptr)
		return true;

	return backtrackForClause(*result);
}

template <Semantics::SemanticsType S>
double Solver<S>::calculate()
{
	//If we have 0 arguments, there is only the empty set
	if (instance.getNumberOfArguments() == 0)
	{
		printAssignment();
		return 1.0;
	}

	//At dl 0, we first do all assignments that are forced
	//Arguments that have incoming attacks that only contain themselves are out
	for (auto [begin, end] = instance.getAttackIterator(); begin != end; begin++)
		if (begin->getMemberCount() == 1)//If only 1 member, then it is only the argument itself
			if (setAndPropagate(begin->getAttackedArgument(), -1, nullptr) != nullptr)
				return 1.0;

	//Now we do all required assignments provided by the caller
	for (auto [begin, end] = instance.getRequiredArgumentsIterator(); begin != end; begin++)
	{
		auto& [argument, sign] = *begin;
		if (argument->getValue() * -1 == sign || setAndPropagate(*argument, sign, nullptr) != nullptr)
			return 1.0; //Assignment causes conflict
	}

	//And finally, we compute the grounded extension.
	//For the stable semantics, we use it as the base of the search.
	//For the admissible semantics, only the arguments it attacks are set out. However, we skip this if a proof is required, as we cannot represent it.
	if (S == Semantics::stable || !proofFile)
		if (!computeGrounded())
			return 1.0;

	if constexpr (S == Semantics::stable)
		if (!addStabilityClauses())
			return 1.0;

	//Apply heuristics. We use it as the initial guess order. We base the initial activity on the position, therefore the heap property is satisfied
	sortedArguments = heuristics.apply(instance);
	for (auto [begin, end] = instance.getArgumentsIterator(); begin != end; begin++)
		begin->setPosition(NOT_IN_HEAP); //Reset the position member of all arguments, including the ones already set at DL 0
	decisionHeap = sortedArguments;
	for (size_t i = 0; i < decisionHeap.size(); i++) //Set the initial activity based on the position provided by the heuristics
	{
		decisionHeap[i]->setHeuristicsValue(1.0 - (double)i / (double)decisionHeap.size());
		decisionHeap[i]->setPosition(i);
	}
	searchStartTrailSize = assignedArguments.size();

	//Start guessing
	while (true)
	{
		if (Helper::receivedSignal())
			return max(percentageSolvedMax, calculatePercentageSolved()); //Solver interrupted by signal

		checkAndForgetClauses(); //Forget clauses if necessary		
		checkAndCleanSemanticsWatches(); //Remove stale semanticsWatches if necessary

		//We use the argument with the highest activity, if there is one and remove it from the heap. We add it again later when it is reset
		Argument* nextArgument = nullptr;
		while (!decisionHeap.empty())
		{
			if (decisionHeap[0]->getValue() == 0) //We found our next argument
			{
				nextArgument = decisionHeap[0];
				break;
			}
			heapRemoveTop(); //The argument was already assigned but not removed from the heap, as this is done lazily here.
			iterationsSinceSemanticsWatchCheck++; //Those arguments also count towards the semantics watch cleanup interval
		}

		if (nextArgument == nullptr)
		{
			//We have a full assignment
			if (printAssignment())
				return max(percentageSolvedMax, calculatePercentageSolved()); //Required number of models found

			if (currentDl == 0)
				return 1.0; //No further backtracking possible			

			//Flip last decision literal
			currentDl--;
			backjumpingBound = currentDl;
			Sign oldSign = 1;
			Argument* nextGuessArgument = backtrackToCurrentDL(oldSign, false); //Cannot be null as we just decreased from a DL > 0
			if (!doAssignment(*nextGuessArgument, oldSign * -1, nullptr))
				return 1.0;
			continue;
		}

		//Guess for the current argument. An argument is always guessed in first
		currentDl++;
		if (!doAssignment(*nextArgument, 1, nullptr))
			return 1.0;
	}
}

template <Semantics::SemanticsType S>
double Solver<S>::calculatePercentageSolved()
{
	//We consider the arguments in the order of assignedArguments, starting with the ones assigned after DL0.
	//As we always start with guessing in, if an argument is set to out (flipped or propagated), the part of the search space with the same earlier assignments and this argument in has already been exhausted.
	//Therefore, if it is the k-th assignment, it contributes a share of 2^(-k).
	double percentageSolved = 0;
	double share = 0.5;
	for (size_t i = searchStartTrailSize; i < assignedArguments.size() && i < searchStartTrailSize + PERCENTAGE_SOLVED_POSITIONS; i++, share /= 2)
	{
		if (assignedArguments[i]->getValue() == -1)
			percentageSolved += share;
	}
	return percentageSolved;
}

template <Semantics::SemanticsType S>
void Solver<S>::bumpActivity(Argument& argument)
{
	//An argument assigned at DL0 will never be guessed, so we ignore it
	if (argument.getDl() == 0)
		return;

	argument.setHeuristicsValue(argument.getHeuristicsValue() + activityIncrement);
	if (argument.getPosition() != NOT_IN_HEAP)
		heapBubbleUp(argument.getPosition());
}

template <Semantics::SemanticsType S>
void Solver<S>::decayActivities()
{
	//We do not change the activity of all arguments but instead increase the increment and scale all values down when they become too large
	activityIncrement /= ACTIVITY_DECAY;
	if (activityIncrement > 1e100)
	{
		for (auto argument : sortedArguments)
			argument->setHeuristicsValue(argument->getHeuristicsValue() * 1e-100);
		activityIncrement *= 1e-100;
	}
}

template <Semantics::SemanticsType S>
void Solver<S>::heapBubbleUp(size_t index)
{
	Argument* argument = decisionHeap[index];
	double const activity = argument->getHeuristicsValue();
	while (index > 0) //Not the root
	{
		size_t parent = (index - 1) / 2;
		if (decisionHeap[parent]->getHeuristicsValue() >= activity) //Heap property: children always have lower or equal activity than their parents
			break;

		//Parent has lower activity -> swap places
		decisionHeap[index] = decisionHeap[parent];
		decisionHeap[index]->setPosition(index);
		index = parent;
	}
	decisionHeap[index] = argument;
	argument->setPosition(index);
}

template <Semantics::SemanticsType S>
void Solver<S>::heapBubbleDown(size_t index)
{
	Argument* argument = decisionHeap[index];
	double const activity = argument->getHeuristicsValue();
	size_t const size = decisionHeap.size();
	while (true)
	{
		size_t child = 2 * index + 1; //First child
		if (child >= size) //We have reached the end of the tree
			break;
		if (child + 1 < size && decisionHeap[child + 1]->getHeuristicsValue() > decisionHeap[child]->getHeuristicsValue())
			child++; //The second child has higher activity than the first
		if (activity >= decisionHeap[child]->getHeuristicsValue()) //Our activity is higher or equal to both children (if they exist), thus we found the target position
			break;
		decisionHeap[index] = decisionHeap[child]; //The child with the higher activity has a higher activity than ours -> switch places
		decisionHeap[index]->setPosition(index);
		index = child;
	}
	decisionHeap[index] = argument;
	argument->setPosition(index);
}

template <Semantics::SemanticsType S>
void Solver<S>::heapInsert(Argument& argument)
{
	//Start at the last leaf and bubble up
	argument.setPosition(decisionHeap.size());
	decisionHeap.push_back(&argument);
	heapBubbleUp(decisionHeap.size() - 1);
}

template <Semantics::SemanticsType S>
void Solver<S>::heapRemoveTop()
{
	//Remove the root argument, i.e. the one with the highest activity and bubble down the last leaf
	decisionHeap[0]->setPosition(NOT_IN_HEAP);
	Argument* last = decisionHeap.back();
	decisionHeap.pop_back();
	if (!decisionHeap.empty())
	{
		decisionHeap[0] = last;
		last->setPosition(0);
		heapBubbleDown(0);
	}
}

template class Solver<Semantics::SemanticsType::stable>;
template class Solver<Semantics::SemanticsType::admissible>;