#pragma once

#include <vector>
#include <string>
#include "Misc.hpp"
using namespace std;

class Argument;

/**
 * Represents a Clause
 */
class Clause
{
	public:
		/**
		* The types of clauses
		*/
		enum class ClauseType { Attack, SelfAttack, Learned, Forgotten };

	private:
		/**
		 * The ID of the clause
		 */
		ID id = 0;
		/**
		 * The index in the members vector of the argument that is the first watched argument
		 */
		size_t firstWatch = 0;
		/**
		 * The index in the members vector of the argument that is the second watched argument
		 */
		size_t secondWatch = 0;

		/**
		 * The members of this clause
		 */
		vector<Lit> members;
		/**
		 * The type of the clause
		 */
		ClauseType clauseType;
		/**
		 * The literal block distance (LBD) of this clause. This is the number of distinct decision levels of the members of this clause when it was built. Used in clause forgetting, where clauses with high LBD are forgotten first
		 */
		unsigned int lbd = 0;
		/**
		 * The usage counter of the clause. Only relevant for learned and forgotten clauses
		 */
		ID usageCounter = 0;
		/**
		 * The index in the instance's forgotten clauses vector. Only relevant for forgotten clauses
		 */
		size_t indexInForgottenClausesVector = 0;

	public:

		/**
		 * Creates a new clause with a given id, initial capacity and type
		 */
		Clause(ID const& id, size_t const& capacity, ClauseType const& clauseType);

		/**
		 * Creates a new clause with a given id and type with initial capacity 0
		 */
		Clause(ID const& id, ClauseType const& clauseType);		

		Clause(const Clause& other) = default;
		Clause(Clause&& other) = default;
		Clause& operator=(const Clause & other) = default;
		Clause& operator=(Clause&& other) = default;

		/**
		 * Resets the clause by setting the watches to 0, setting the clause type and clearing the members so that it is in a known state and can be reused
		 */
		void reset(ClauseType const& clauseType);

		/**
		 * Allocates a given number of members.
		 */
		void reserveMemberSize(size_t const& size);

		/**
		 * Sets the id of the clause
		 */
		void setId(ID const& id);

		/**
		 * {@return Returns the id of this clause}
		 */
		ID getId() const;

		/**
		 * Sets the attacked argument of the clause and adds it to the attackers of the argument. Updates the watches if appropriate
		 * Only relevant for the original attacks of the instance, not for learned clauses
		 */
		void setAttacked(Argument& argument, Sign const& sign);

		/**
		 * {@return Returns the attacked argument. Only allowed for attacks or self attacks}
		 */
		Argument& getAttackedArgument() const;

		/**
		 * Adds an argument to the members of this attack and updates the watches if appropriate
		 */
		void addArgument(Argument& argument, Sign const& sign);

		/**
		 * {@return Returns a pair of the start and end iterators over the members of this clause}
		 */
		pair<vector<Lit>::iterator, vector<Lit>::iterator> getMembersIterator();

		/**
		 * {@return The literal corresponding to the member at the given index}
		 */
		Lit litAt(size_t const& index) const;

		/**
		 * {@return A pointer to the literals of this clause}
		 */
		Lit const* litData() const;

		/**
		 * {@return Returns the count of members of this attack}
		 */
		size_t getMemberCount() const;

		/**
		 * Increments the use counter of this clause by 1
		 */
		void incrementUseCounter();

		/**
		 * Decrements the use counter of this clause by 1
		 *
		 * @return True iff the usage counter is 0 after decrement
		 */
		bool decrementUseCounter();

		/**
		 * {@return True iff the clause is not used, i.e. the usage counter == 0}
		 */
		bool isNotUsed();

		/**
		 * Marks the clause as an attack that contains the attacked argument as member
		 */
		void markAsSelfAttack();

		/**
		 * Marks the clause as forgotten with the given index. Only allowed for clauses that are flagged as learned		 
		 */
		void markAsForgotten(size_t const& index);

		/**
		 * Updates the forgotten list index of this clause. Only allowed for clauses that are marked as forgotten
		 */
		void setForgottenIndex(size_t const& index);

		/**
		 * {@return Returns the forgotten index of the clause. Only valid for clauses that are marked as forgotten}
		 */
		size_t getForgottenIndex() const;

		/**
		 * {@return The literal block distance of this clause}
		 */
		unsigned int getLbd() const;

		/**
		 * Sets the literal block distance of this clause
		 */
		void setLbd(unsigned int lbd);

		/**
		 * {@return Returns true iff this clause is an attack of the original instance that contained a self attack}
		 */
		bool isSelfAttack() const;

		/**
		 * {@return Returns true iff this clause is marked as forgotten}
		 */
		bool isForgotten() const;

		/**
		 * {@return Returns true iff this clause is marked as attack}
		 */
		bool isAttack() const;

		/**
		 * {@return A body argument of this attack that is out, or nullptr if there is none. Only returns reasonable data for clauses that represent attacks and that are not self-attacks.}
		 */
		Argument* getBlockingMember() const;

		/**
		 * {@return The index of the first watched argument }
		 */
		size_t getFirstWatch();

		/**
		 * {@return The index of the second watched argument }
		 */
		size_t getSecondWatch();

		/**
		 * {@return Sets the provided watch of this clause. Will do nothing if the watch did not change. Returns true if the argument has been moved in its watchedIn vector}
		 */
		bool setWatch(bool const& isFirst, size_t const& index);

		/**
		* Moves the given watch to the member with the given index and adds this clause to its watchedIn list.
		* For performance reasons, we do not remove this clause from the watchedIn list of the old argument. This must be done by the caller.
		*/
		void moveWatch(bool const& isFirst, size_t const& index);

		/**
		 * Removes this clause from the watchedIn lists of its watched members. Used when the clause is forgotten. Illegal to be called while the watchedIn list is traversed
		 */
		void removeWatches();

		/**
		 * Prints the trace of the current clause to stdout (for debugging purposes)
		 */
		void printTrace();
};

