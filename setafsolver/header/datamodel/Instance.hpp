#pragma once

#include <vector>
#include <deque>
#include <cassert>
#include <memory>
#include <fstream>

#include "Misc.hpp"
#include "Argument.hpp"
#include "Clause.hpp"


using namespace std;

/**
 * Represents a SETAF instance
 */
class Instance
{							
	private:

		/**
		* The arguments of the instance
		*/
		vector<Argument> arguments;

		/**
		 * The required arguments with signs
		 */
		vector<pair<Argument*, Sign>> requiredArguments;

		/**
		 * The attacks of the instance
		 */
		vector<Clause> attacks;

		/**
		 * All added clauses
		 * Not a vector as the reallocations would cause the references in arguments and clauses to go invalid
		 */
		deque<Clause> addedClauses;

		/**
		 * All learned clauses
		 */
		deque<Clause*> learnedClauses;

		/**
		 * All clauses that have been marked as forgotten but are still used somewhere
		 */
		vector<Clause*> forgottenClauses;

		/**
		 * All clauses that have been forgotten and can be used again
		 */
		vector<Clause*> availableClauses;

		/**
		 * The next clause id to use
		 */
		ID nextClauseID;		

		/**
		 * The proof file to which clause deletions are written or nullptr if deletions are not written
		 */
		ofstream* deletionProofFile = nullptr;

		/**
		 * {@return a new clause with the given initial capacity and type, either a recycled clause that has been forgotten or a new one}
		 */
		Clause& getNewClause(size_t const& capacity, Clause::ClauseType const& clauseType);

		/**
		 * Writes the deletion of the clause to the proof file.
		 */
		void writeProofDeletion(Clause* clause);

	public:
		
		/**
		 * Create a new instance object
		 */
		Instance(ID const& numArguments, ID const& numAttacks);

		Instance(const Instance& other) = delete;
		Instance(Instance&& other) = default;
		Instance& operator=(const Instance& other) = delete;
		Instance& operator=(Instance&& other) = default;
		
		/**
		 * {@return the attack with the given id}
		 */
		Clause& getAttack(ID const& id);

		/**
		 * {@return the argument with the given id}
		 */
		Argument& getArgument(ID const& id);

		/**
		 * {@return the number of arguments}
		 */
		size_t getNumberOfArguments() const;

		/**
		 * Adds the given value to the list of required arguments
		 */
		void addRequiredArgument(Argument& argument, Sign const& sign);

		/**
		 * {@return a copy of the vector of all arguments}
		 */
		vector<Argument*> getArgumentsCopy();

		/**
		 * {@return a pair consisting of the begin and end iterator of the attack clause}
		 */
		pair<vector<Clause>::iterator, vector<Clause>::iterator> getAttackIterator();		

		/**
		 * {@return a pair consisting of the begin and end iterator of the arguments}
		 */
		pair<vector<Argument>::iterator, vector<Argument>::iterator> getArgumentsIterator();

		/**
		 * {@return a pair consisting of the begin and end iterator of the required arguments}
		 */
		pair<vector<pair<Argument*, Sign>>::iterator, vector<pair<Argument*, Sign>>::iterator> getRequiredArgumentsIterator();

		/**
		 * {@return the number of attacks}
		 */
		size_t getNumberOfAttacks() const;		

		/**
		 * {@return a new clause flagged as learned clause with the given initial capacity, either a recycled clause that has been forgotten or a new one}
		 */
		Clause& getNewLearnedClause(const size_t& capacity);

		/**
		 * {@return a new clause that is not part of the instance but is also never forgotten}
		 */
		Clause& getNewPermanentClause(const size_t& capacity);

		/**
		 * Removes the given clause from the list of forgotten clauses and adds it to the list of available clauses, if the clause is marked as forgotten
		 */
		void recycleClause(Clause& clause);

		/**
		 * Gets the number of learned clauses that have not yet been forgotten
		 */
		size_t getNumberOfLearnedClauses() const;

		/**
		 * Forgets the given number of learned clauses. We forget clauses based on LBD, highest first and based on age as tiebreaker, oldest first.
		 */		
		void forgetClauses(size_t amountOfClausesToForget);

		/**
		 * Sets the proof file to which clause deletions are written or nullptr if they are not written (any more)
		 */
		void setDeletionProofFile(ofstream* proofFile);
};