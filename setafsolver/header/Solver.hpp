#pragma once

#include <vector>
#include <utility>
#include <chrono>

#include "./datamodel/Misc.hpp"
#include "./datamodel/Instance.hpp"
#include "./datamodel/Argument.hpp"
#include "./datamodel/Clause.hpp"
#include "../header/datamodel/Heuristics.hpp"
#include "../header/tools/TimestampSet.hpp"
#include "../header/datamodel/Semantics.hpp"

using namespace std;

template <Semantics::SemanticsType S>
class Solver
{
	private:
		/**
		 * The number of iterations of the main loop plus the number of arguments skipped by it between two checks of the size of the semanticsWatches of the arguments
		 */
		static constexpr size_t SEMANTICS_WATCH_CHECK_INTERVAL = 1 << 16;

		/**
		 * The minimal number of semanticsWatch entries required before we clean up
		 */
		static constexpr size_t SEMANTICS_WATCH_MIN_THRESHOLD = 1 << 20;

		/**
		 * If an argument entails at most STABILITY_CLAUSE_LIMIT implicit clauses, we add them before the search at once.
		 */
		static constexpr size_t STABILITY_CLAUSE_LIMIT = 16;

		/**
		 *  The number of positions we consider for the solved percentage count. Every argument cuts the search space in half.
		 *  We only consider the first PERCENTAGE_SOLVED_POSITIONS as anything beyond that would not be representable by the precision of the printed report.
		 */
		static constexpr ID PERCENTAGE_SOLVED_POSITIONS = 64;

		/**
		 * A factor describing how fast the impact on the activity of older conflicts shrinks with every subsequent conflict
		 */
		static constexpr double ACTIVITY_DECAY = 0.95;

		/**
		 * A dummy position that signals that an argument with this position value is currently not in the activity heap.
		 */
		static constexpr ID NOT_IN_HEAP = std::numeric_limits<ID>::max();

		/**
		 * The instance to solve
		 */
		Instance& instance;

		/**
		 * The heuristics to use
		 */
		Heuristics const& heuristics;

		/**
		 * The time at which the first model has been found
		 */
		chrono::time_point<chrono::high_resolution_clock>& firstModelTime;

		/**
		 * The number of models found
		 */
		unsigned long& modelCount;

		/**
		 * The percentage of the search space that has been checked
		 */
		double& percentageSolved;

		/**
		 * The number of models to find or 0 for unlimited
		 */
		unsigned long& numberOfModels;

		/**
		 * Indicates whether models should be printed to stdout
		 */
		bool const& printModels;

		/**
		 * The number of learned clauses that, when reached, causes a new forget cycle
		 */
		double learnedClausesToForgetThreshold;

		/**
		 * The percentage of learned clauses that are forgotten during a forget cycle
		 */
		double const& clForgetPercentage;

		/**
		 * The factor that the forget threshold increases per forget cycle
		 */
		double const& clGrowthRate;

		/**
		 * The increase in the threshold of the forget cycle as a multiple of the number of arguments. Added after the growth factor has been applied.
		 */
		double const& clGrowthIncrement;

		/**
		 * The increase in activity an argument gets when it is part of a conflict
		 */
		double activityIncrement = 1.0;

		/**
		 * The number of assignments that were made before guessing started
		 */
		size_t searchStartTrailSize = 0;

		/**
		 * The current decision level
		 */
		DL currentDl = 0;

		/**
		 * The decision level to which a back jump can occur at most to ensure that no solutions are repeated
		 */
		DL backjumpingBound = 0;

		/**
		 * The initial order of the arguments as decided by the heuristics. The actual guess order of the solver is decided dynamically based on the activity of the arguments.
		 */
		vector<Argument*> sortedArguments;

		/**
		 * A binary heap of all arguments that still need guessing. Heap property based on the activity of the arguments stored in the heuristics value: children have lower or equal activity than their parent
		 * The position of an argument is the index in the heap. Arguments only get removed lazily in the main guessing loop and not when assigned for performance.
		 */
		vector<Argument*> decisionHeap;

		/**
		 * The highest percentage of search space explored. We keep the maximum to account for backjumps
		 */
		double percentageSolvedMax = 0;

		/**
		 * Holds the assigned arguments
		 */
		vector<Argument*> assignedArguments;

		/**
		 * The index in assignedArguments of the next argument which still needs propagation for its consequences. All previous arguments have been handled.
		 */
		size_t propagationStart = 0;

		/**
		 * A helper vector for backtrackForClause. If a conflict occurs, it holds all the clauses that need checking again. Member to avoid reallocation.
		 */
		vector<Clause*> helperVectorPendingClauses;

		/**
		 * The number of iterations of the main loop plus the number of arguments skipped by it since the size of the semanticsWatches of the arguments was last checked
		 */
		size_t iterationsSinceSemanticsWatchCheck = 0;

		/**
		 * The threshold of the number of semanticsWatch entries that entail cleanup
		 */
		size_t semanticsWatchCleanupThreshold = SEMANTICS_WATCH_MIN_THRESHOLD;

		/**
		 * A helper set that can be used for keeping track of argument IDs. Member to avoid reallocation.
		 */
		TimestampSet helperSetID;

		/**
		 * A helper set of decision levels, used to compute the LBD of new clauses. Member to avoid reallocation.
		 */
		TimestampSet helperSetDL;

		/**
		 * A helper vector that can be used to keep track of the members of a learned clause below the highest dl during conflict analysis. Member to avoid reallocation.
		 */
		vector<Lit> helperVectorLearnedMembers;

		/**
		 * A helper stack for the search through the reasons during learned clause minimization. Member to avoid reallocation.
		 */
		vector<Argument*> helperVectorStack;

		/**
		 * Used during learned clause minimization. Holds the IDs of all the arguments that have been marked as implied by the clause in helperSetID. Member to avoid reallocation.
		 */
		vector<ID> helperVectorMarked;

		/**
		 * A helper buffer that holds the text of the model that is currently printed. Member to avoid reallocation.
		 */
		string helperModelBuffer;

		/**
		 * The file to which the proof is written.
		 */
		std::unique_ptr<ofstream>& proofFile;

	public:
		/**
		 * Create a new solver with the given instance
		 */
		Solver<S>(Instance& instance, Heuristics const& heuristics, chrono::time_point<chrono::high_resolution_clock>& firstModelTime, unsigned long& modelCount, double& percentageSolved, unsigned long& numberOfModels, bool const& printModels, double const& clForgetPercentage, double const& clGrowthRate, double const& clGrowthIncrement, std::unique_ptr<ofstream>& proofFile);
		Solver<S>(const Solver<S>& other) = default;
		Solver<S>(Solver<S>&& other) = default;
		Solver<S>& operator=(const Solver<S>& other) = default;
		Solver<S>& operator=(Solver<S>&& other) = default;

		
		/**
		 * Starts the solving process
		 */		
		void solve();	

	private:

		/**
		 * Prints the current assignment if printModels is true and increments the model counter
		 *
		 * @return True if the required number of models have been found
		 */
		bool printAssignment();

		/**
		* Checks whether the threshold has been reached and if yes, marks the appropriate number of clauses as forgotten
		*/
		void checkAndForgetClauses();

		/**
		 * Removes stale semanticsWatch entries if the threshold is exceeded to stop them from exploding. Must only be called when all assignments are propagated.		 
		 */
		void checkAndCleanSemanticsWatches();

		/**
		 * Write the clause to the proof file.
		 */		
		void writeProofClause(Clause& clause, bool isImplicitClause);

		/**
		 * Sets the literal block distance of the given new clause, i.e. the number of different decision levels of its members. Unassigned members count as one more level
		 */
		void setLbd(Clause& clause);

		/**
		 * {@return True if the given member of a learned clause is implied by the other members. This is the case if each chain of reasons from it ends in members marked in helperSetID or in assignments at DL0}
		 * @param memberLevels A bit mask of the decision levels of the members, modulo 32. The search is limited to arguments with DL included in the mask, possibly keeping a member that could have been removed. A chain that uses a DL without members ends in the decision of that level if it does not include an argument that has been asserted at backjumpingBound above the levels of its reason.
		 */
		bool isRedundant(Argument& member, uint32_t memberLevels);

		/**
		 * Builds the implicit clause for the stable semantics that represents the conflict that occurred when assigning the given argument
		 */
		Clause& buildImplicitClause(Argument& arg);

		/**
		 * Builds the implicit clause for the admissible semantics for the given clause
		 */
		Clause& buildImplicitClauseAdmissibility(Argument& arg, Clause& clause);

		/**
		 * Recomputes the watched attack for an argument for stability.
		 * Every argument assigned -1 needs an attack of the original instance that attacks it. Here, we try to find such a clause and set the stability watches.
		 */
		Clause* recomputeWatchedAttack(Argument& arg, size_t* const forAttackIndex);

		/**
		 * Sets up the admissibility watches required to ensure that an in argument is defended.
		 */
		Clause* recomputeAdmissibilityWatches(Argument& argument, AdmissibilityWatch* previousWatch);

		/**
		 * Checks a given clause by updating watches. If the clause is asserting, the asserted argument is assigned. However, consequences are not propagated but instead rely on the next propagate call.
		 * @return the clause if it is conflicting and nullptr otherwise
		 */
		Clause* checkClause(Clause& clause, Argument* argument);

		/**
		 * Does the assignment for the provided argument with sign and reason. However, consequences are not propagated but instead rely on the next propagate call.
		 * @return The reason should the argument already be assigned the opposite value. Otherwise, nullptr
		 */
		Clause* assign(Argument& argument, Sign value, Clause* reason);

		/**
		 * Propagates the consequences that are still due, i.e. from propagationStart onwards
		 * @return If a conflict occurs, a clause representing it. Otherwise, nullptr
		 */
		Clause* propagate();

		/**
		 * Propagates the consequences of the assignment of the provided argument. These stem from the clauses it is watched in and the semantics watches.
		 * Does assign arguments that are asserted. However, consequences are not propagated but instead rely on the next propagate call.
		 * @return If a conflict occurs, a clause representing it. Otherwise, nullptr
		 */
		Clause* propagateArgument(Argument& argument);

		/**
		 * Sets the given value for the given argument and propagates all consequences
		 * @return A clause representing the conflict if one occurred as consequence of the assignment
		 */
		Clause* setAndPropagate(Argument& argument, Sign value, Clause* reason);

		/**
		 * Resolves a conflicting clause by generating an asserting resolvent clause and updates the current DL to backtrack to
		 * @param uipArgument Will be set to the UIP argument if we backtrack to it
		 * @return a resolvent clause or nullptr, if no further backtracking is possible and the solver is done
		 */
		Clause* resolveConflictAndUpdateDL(Clause& conflictingClause, Argument** uipArgument);

		/**
		 * Backtracks based on a given clause		 
		 * @return false if no further backtracking is possible and the solver is finished
		 */
		bool backtrackForClause(Clause& conflictingClause);

		/**
		 * Undoes all assignments done at a decision level higher than the current one and adds the unassigned arguments to the decision heap
		 * @param oldSign the value that the returned argument had before
		 * @param reinsertDecision Whether or not the argument should be added to the decision heap. False, if the argument gets reassigned right away
		 * @return the last unassigned argument, i.e. the decision of the lowest decision level that was undone
		 */
		Argument* backtrackToCurrentDL(Sign& oldSign, bool reinsertDecision);

		/**
		 * Computes the grounded extension. The arguments it attacks are set out. In addition, for stable, the arguments included are also set in.
		 * @return false if an assignment caused a conflict
		 */
		bool computeGrounded();

		/**
		 * For all arguments that entail at most STABILITY_CLAUSE_LIMIT implicit clauses, add them all at once
		 * @return false if an assignment caused a conflict
		 */
		bool addStabilityClauses();

		/**
		 * Does an assignment and handles backtracking
		 */
		bool doAssignment(Argument& argument, Sign sign, Clause* reason);

		/**
		 * Calculates the extensions
		 * @return the percentage of the search space that has been exhausted
		 */
		double calculate();

		/**
		 * Calculates how much of the search space has been exhausted by the current assignment
		 * @return the percentage of the search space that has been exhausted
		 */
		double calculatePercentageSolved();

		/**
		 * Used when the provided argument was part of a conflict and increases its activity based on activityIncrement
		 */
		void bumpActivity(Argument& argument);

		/**
		 * Shrinks the weight of the conflicts observed so far based on ACTIVITY_DECAY
		 */
		void decayActivities();

		/**
		 * Bubbles up the argument at the given index in the decision heap until it satisfies the heap property, i.e. the activity of its parent is bigger than or equal to its own
		 */
		void heapBubbleUp(size_t index);

		/**
		 * Bubbles down the argument at the given index in the decision heap until it satisfies the heap property, i.e. the activity of its children is less than or equal to its own
		 */
		void heapBubbleDown(size_t index);

		/**
		 * Adds the given argument to the decision heap based on the activity stored in the heuristics value of the argument.
		 */
		void heapInsert(Argument& argument);

		/**
		 * Removes the argument with the highest activity from the decision heap
		 */
		void heapRemoveTop();
};