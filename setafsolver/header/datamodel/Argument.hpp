#pragma once

#include <vector>
#include <string>
#include <limits>

#include "Misc.hpp"

using namespace std;

class Clause;
class Instance;

class Argument; // forward declaration

/**
 * Represents an entry in the watchedIn list. In addition to the clause, we store a blocker literal for performance.
 * Before doing the full watchedIn check, we first check the blocker. If it is satisfied, we do not need to dereference any further as the clause is already satisfied.
 */
struct Watch
{
	Clause* clause;
	Lit blocker;
};

class AdmissibilityWatch
{
public:

	/// The argument that needs to be defended
	Argument& argument;
	/// The index of the attack that we are trying to defeat
	size_t attack;
	/// The index of the argument in attack that we try to defeat
	size_t attack_arg;
	/// The index of the attack onto attack_arg that we currently try to trigger
	size_t defeating_attack;	

	AdmissibilityWatch(Argument& argument, size_t attack, size_t attack_arg, size_t defeating_attack) noexcept;
};

/**
 * Represents an Argument
 */
class Argument
{
	private:

		using StabilityWatch = std::pair<Argument*, size_t>;

		///The ID of the argument. The same that is used in the input file
		ID id;

		//A pointer to the array of all arguments so we can access it
		static inline Argument* base = nullptr;

		//For cache locality, we keep an additional copy of the current literal values here and keep them in sync with the value field inside arguments
		static inline vector<Sign> litValueStorage;

		//The watch lists of all literals, indexed by literal, i.e. 2 per argument (2*id + 1 for negative sign).
		//For cache locality kept static so that moving a watch during propagation does not need to dereference the argument for the new watched literal
		static inline vector<vector<Watch>> watchStorage;

		///The position of this argument in the list of arguments of the accompanying instance. After the heuristics was applied during solving, it holds the position of the argument in the decision heap.
		ID position;

		///The name of the argument. Either the number or the name
		string name;

		///The decision level at which this argument has been assigned a value
		DL dl = std::numeric_limits<ID>::max();

		///The value that this argument has been assigned, either 0 for unassigned, -1 for out or 1 for in
		Sign value = 0;

		///The reason that this argument has been assigned the current value. Either NULL if it is unassigned or is a guess and the asserting Clause otherwise
		Clause* reason = nullptr;

		///A value used to compute heuristics. Will be initialized to the number of attacks this argument occurs in by the parser but can be changed later. During the search, it holds the activity of the argument, therefore deciding the guess order.
		double heuristicsValue = 0.0;

		///The attacks of the original instance that attack this argument
		vector<Clause*> attackedBy;

		///Stores for each attack in attackedBy, a member of its body arguments that was out when the attack was last checked, or nullptr if no such exists.
		///We use it to check that the attack is still blocked without needing to dereference the entire attack		
		vector<Argument*> attackedByBlocker;

		///The index of the attack in attackedBy that is used as witness for the stability of this argument if its value is set to -1
		size_t watchedInAttackIndex = 0;
				
		///In case of stability: A list of all arguments that use this argument as witness for stability. The second pair element is the index of the attack for which this argument is one of the witnesses
		///In case of admissibility: A tuple of values stating which argument is currently watched
		union SemanticsWatch { 
			StabilityWatch     stability;
			AdmissibilityWatch admissibility;			

			SemanticsWatch(StabilityWatch const& watch) : stability(watch) {}
			SemanticsWatch(AdmissibilityWatch const& watch) : admissibility(watch) {}
		};
		std::vector<SemanticsWatch> semanticsWatch;
		
		/// Used to ensure admissibility. Entry (a, d) at index [i] ensures that attack attackedBy[i] is defeated by attack d against argument a
		/// Initialized lazy if required
		std::vector<std::pair<size_t, size_t>> defenseWatch;

		/// Used for the admissibility check. The hint is the index of the last attack on this argument that was not blocked. The next search will start with that.
		size_t defeatingAttackHint = 0;

	public:

		/**
		 * Creates a new argument with the given id. The position equals the id, the name is the number of the argument in the instance file, i.e. id + 1
		 */
		Argument(ID const& id);

		Argument(const Argument& o) = default;
		Argument(Argument&& o) = default;
		Argument& operator=(const Argument& o) = default;
		Argument& operator=(Argument&& o) = default;
		~Argument() = default;

		/**
		 * Initializes the pointer to the arguments and the literal store. Must be called once at the start of the program before solving after the arguments are fixed
		 */
		static void initTables(Argument* arguments, size_t count);

		/**
		 * {@return The literal of the argument with the provided id and sign}
		 */
		static Lit makeLit(ID const& id, Sign const& sign);

		/**
		 * {@return The argument corresponding to the given literal}
		 */
		static Argument* argOf(Lit const& lit);

		/**
		 * {@return The sign of the given literal}
		 */
		static Sign signOf(Lit const& lit);

		/**
		 * {@return The current value of the given literal}
		 */
		static Sign litValue(Lit const& lit);

		/**
		 * {@return The value of the argument of the given literal}
		 */
		static Sign argValue(Lit const& lit);

		/**
		 * {@return A pointer to the literal value storage}
		*/
		static Sign const* litValues();

		/**
		 * {@return The list of all clauses in which the given literal is watched}
		 */
		static vector<Watch>& watchListOf(Lit const& lit);

		/**
		 * {@return The literal of this argument with the given sign}
		 */
		Lit lit(Sign const& sign) const;

		/**
		 * Sets the name of this argument
		 */
		void setName(string const& name);

		/**
		 * Gets the name of the argument, either the number as string or the name if supplied
		 */
		string const& getName() const;

		/**
		 * Gets the id of this argument
		 */
		ID getId() const;

		/**
		 * Gets the decision level at which this argument has been assigned, or the maximum value of DL if it is unassigned
		 */
		DL getDl() const;

		/**
		 * Sets the position of this argument
		 */
		void setPosition(ID const& position);

		/**
		 * Gets the position of this argument
		 */
		ID getPosition() const;

		/**
		 * Sets the value of this argument
		 */
		void setValue(Sign const& value, DL const& dl, Clause* reason);

		/**
		 * Gets the value of this argument
		 */
		Sign getValue() const;		

		/**
		 * Add the given clause to the list of clauses that watch this argument, with the given member of the clause as blocker
		 * Increments the usage counter of the clause
		 */
		void addWatchedIn(Clause& clause, Sign const& sign, Lit const& blocker);

		/**
		 * {@return The list of the clauses that this argument is watched in with the given sign. Used by propagation for compacting the list during traversal}
		 */
		vector<Watch>& getWatchedInList(Sign const& sign);

		/**
		 * Removes the given clause from the list of clauses that watch this argument. The caller must ensure that the argument is watched in this clause before calling.
		 * Returns true if the usage counter of the clause hit 0 after removal
		 */
		bool removeWatchedIn(Clause& clause, Sign const& sign);

		/**
		 * Sets the heuristics value of this argument to the given value
		 */
		void setHeuristicsValue(double const& value);

		/**
		 * Gets the heuristics value of this argument
		 */
		double getHeuristicsValue() const;

		/**
		 * Add the given clause to the list of clauses attacking this argument
		 */
		void addAttackedBy(Clause& clause);

		/**
		 * Gets the attacking clause with a given index
		 */
		Clause& getAttackingClause(size_t const& index) const;

		/**
		 * Gets the number of attacks of the original instance attacking this argument
		 */
		size_t getAttackedByCount() const;

		/**
		 * {@return A member of the body arguments of the attacking clause with the given index that was out when the attack was last checked or nullptr if there is none}
		 */
		Argument* getAttackBlocker(size_t const& index) const;

		/**
		 * Stores that the given argument currently blocks the attacking clause with the given index
		 */
		void setAttackBlocker(size_t const& index, Argument* blocker);

		/**
		 * Gets a pair of the cbegin and cend iterators over the attacking clauses of this argument
		 */
		pair<vector<Clause*>::const_iterator, vector<Clause*>::const_iterator> getAttackedByIterator() const;

		/**
		 * Sets the watched attack index to the given value and adds this argument to the watched argument of all the attackers of this attack
		 * @param clause The clause in which this argument is watched in
		 * @param index The index of clause in the attackedBy vector
		 */
		void setWatchedAttackedIndex(Clause& clause, size_t const& index);

		/**
		 * Gets the watched attack index
		 */
		size_t getWatchedAttackIndex() const;

		/**
		 * {@return True if the stability watch of this argument is empty}
		 */
		bool stabilityWatchIsEmpty() const;

		/**
		 * Removes the last element of the stability watch
		 */
		pair<Argument&, size_t> stabilityWatchPop();

		/**
		 * Add the given argument and index to the stability watch of this argument
		 */
		void stabilityWatchPush(Argument& argument, size_t const& index);

		/**		 
		 * {@return The number of entries in the semanticsWatch of this argument}
		 */
		size_t getSemanticsWatchCount() const;

		/**
		 * Removes all entries from the semanticsWatch of this argument and frees them
		 */
		void clearSemanticsWatch();

		/**
		 * {@return True if the admissibility watch of this argument is empty}
		 */
		bool admissibilityWatchIsEmpty() const;

		/**
		 * Removes the last element of the admissibility watch
		 */
		AdmissibilityWatch admissibilityWatchPop();

		/**
		 * Add the given watch to the admissibility watch of this argument
		 */
		void admissibilityWatchPush(AdmissibilityWatch watch);

		/**
		 * Get the current defending tuple of (size_t defeated_argument_index, size_t defending_attack_index) for attack attack_index. Must only be called after setDefenseWatch has been called before
		 */
		std::pair<size_t, size_t> getDefenseWatch(size_t attack_index) const;

		/**
		 * Sets (defeated_argument_index, defending_attack_index) for attack attack_index. Also initializes defense watch
		 */
		void setDefenseWatch(size_t attack_index, size_t defeated_argument_index, size_t defending_attack_index);

		/**
		 * {@return The index of the attack on this argument at which the search for an attack that is not blocked should start}
		 */
		size_t getDefeatingAttackHint() const;

		/**
		 * Stores the index of an attack on this argument that was found to be not blocked
		 */
		void setDefeatingAttackHint(size_t const& index);

		/**
		 * Return the reason this argument has been assigned the assigned value
		 */
		Clause* getReason();

		/**
		 * Resets the dl and value of this argument, also releasing the reason and thus possibly recycling it
		 */
		void reset(Instance& instance);
};