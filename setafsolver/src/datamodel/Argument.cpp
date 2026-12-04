#include "../../header/datamodel/Argument.hpp"
#include "../../header/datamodel/Clause.hpp"
#include "../../header/datamodel/Misc.hpp"
#include "../../header/datamodel/Instance.hpp"
#include "../../header/tools/Helper.hpp"
#include <iostream>
#include <cassert>

using namespace std;

AdmissibilityWatch::AdmissibilityWatch(Argument& argument, size_t attack, size_t attack_arg, size_t defeating_attack) noexcept
	: argument(argument), attack(attack), attack_arg(attack_arg), defeating_attack(defeating_attack)
{}

Argument::Argument(ID const& id) : id(id), position(id), name(std::to_string(id + 1)) {} ;

void Argument::initTables(Argument* arguments, size_t count)
{
	base = arguments;
	litValueStorage.assign(2 * count, 0);
	watchStorage.clear();
	watchStorage.resize(2 * count);
}

Lit Argument::makeLit(ID const& id, Sign const& sign)
{
	return static_cast<Lit>(id << 1) | (sign < 0 ? 1u : 0u);
}

Argument* Argument::argOf(Lit const& lit)
{
	return base + (lit >> 1);
}

Sign Argument::signOf(Lit const& lit)
{
	return (lit & 1u) ? -1 : 1;
}

Sign Argument::litValue(Lit const& lit)
{
	return litValueStorage[lit];
}

Sign Argument::argValue(Lit const& lit)
{
	return litValueStorage[lit & ~1u];
}

Sign const* Argument::litValues()
{
	return litValueStorage.data();
}

vector<Watch>& Argument::watchListOf(Lit const& lit)
{
	return watchStorage[lit];
}

Lit Argument::lit(Sign const& sign) const
{
	return makeLit(id, sign);
}

void Argument::setName(string const& name)
{
	this->name = name;
}

string const& Argument::getName() const
{
	return name;
}

ID Argument::getId() const
{
	return id;
}

DL Argument::getDl() const
{
	return dl;
}

void Argument::setPosition(ID const& position)
{	
	this->position = position;
}

ID Argument::getPosition() const
{
	return position;
}

void Argument::setValue(Sign const& value, DL const& dl, Clause* reason)
{	
	assert(value >= -1);
	assert(value <= 1);

	//Debug trace output
	#ifdef TRACE
		cout << "\tSet ";
		if (value == -1)
			cout << "-";
		cout << getName() << "@" << dl << " <- ";		
		if (reason == nullptr)
		{
			if (dl == 0)
				cout << "forced" << endl;
			else
				cout << "guess" << endl;
		}
		else
		{
			cout << reason->getId() << " {";			
			reason->printTrace();
			cout << "}" << endl;
		}				
	#endif

	this->value = value;
	this->dl = dl;
	//Keep the literal table in sync with the value field
	litValueStorage[id << 1] = value;
	litValueStorage[(id << 1) | 1] = -value;

	//Arguments should only be assigned if they are currently unassigned, thus there should be no reason set already
	assert(this->reason == nullptr);
	if (reason != nullptr)
		reason->incrementUseCounter();

	this->reason = reason;

}

Sign Argument::getValue() const
{
	return value;
}

void Argument::addWatchedIn(Clause& clause, Sign const& sign, Lit const& blocker)
{
	clause.incrementUseCounter();
	watchStorage[lit(sign)].push_back(Watch{ &clause, blocker });
}

vector<Watch>& Argument::getWatchedInList(Sign const& sign)
{
	return watchStorage[lit(sign)];
}

bool Argument::removeWatchedIn(Clause& clause, Sign const& sign)
{
	//The propagation function in the solver usually already removes the entries while traversing.
	//Thus, this function should only be called in unusual cases when a watch is moved outside of propagation.
	//Therefore, we allow a linear search here while starting at the end to find the recently added clauses first, assuming these are more likely to change. 	
	auto& list = watchStorage[lit(sign)];
	for (size_t index = list.size(); index-- > 0;)
		if (list[index].clause == &clause)
		{
			Helper::swapRemove(list, index);
			return clause.decrementUseCounter();
		}

	assert(false); //We should never get here, as the caller should ensure that the clause is in the watchedIn list
	return false;
}

void Argument::setHeuristicsValue(double const& value)
{
	heuristicsValue = value;
}

double Argument::getHeuristicsValue() const
{
	return heuristicsValue;
}

void Argument::addAttackedBy(Clause& clause)
{
	this->attackedBy.push_back(&clause);
	this->attackedByBlocker.push_back(nullptr);
}

Clause& Argument::getAttackingClause(size_t const& index) const
{
	assert(index < attackedBy.size());
	return *attackedBy[index];
}

size_t Argument::getAttackedByCount() const
{
	return attackedBy.size();
}

Argument* Argument::getAttackBlocker(size_t const& index) const
{
	assert(index < attackedByBlocker.size());
	return attackedByBlocker[index];
}

void Argument::setAttackBlocker(size_t const& index, Argument* blocker)
{
	assert(index < attackedByBlocker.size());
	attackedByBlocker[index] = blocker;
}

pair<vector<Clause*>::const_iterator, vector<Clause*>::const_iterator> Argument::getAttackedByIterator() const
{
	return pair(attackedBy.cbegin(), attackedBy.cend());
}

void Argument::setWatchedAttackedIndex(Clause& clause, size_t const& index)
{
	assert(index < attackedBy.size());
	watchedInAttackIndex = index;

	auto [begin, end] = clause.getMembersIterator();	
	begin++; //Skip first (= attacked argument, i.e. this)
	for (; begin != end; begin++)
		argOf(*begin)->stabilityWatchPush(*this, index);
}

size_t Argument::getWatchedAttackIndex() const
{
	assert(value == -1);
	return watchedInAttackIndex;
}

bool Argument::stabilityWatchIsEmpty() const
{	
	return semanticsWatch.empty();
}

pair<Argument&, size_t> Argument::stabilityWatchPop()
{	
	assert(!semanticsWatch.empty());
	auto& [argument, index] = semanticsWatch.back().stability;
	auto returnValue = pair<Argument&, size_t>(*argument, index);
	semanticsWatch.pop_back();
	return returnValue;
}

void Argument::stabilityWatchPush(Argument& argument, size_t const& index)
{	
	semanticsWatch.emplace_back(StabilityWatch(&argument, index));
}

size_t Argument::getSemanticsWatchCount() const
{
	return semanticsWatch.size();
}

void Argument::clearSemanticsWatch()
{
	semanticsWatch.clear();
	semanticsWatch.shrink_to_fit();
}

bool Argument::admissibilityWatchIsEmpty() const
{
	return semanticsWatch.empty();
}

AdmissibilityWatch Argument::admissibilityWatchPop()
{
	assert(!semanticsWatch.empty());
	auto watch = semanticsWatch.back().admissibility;	
	semanticsWatch.pop_back();
	return watch;
}

void Argument::admissibilityWatchPush(AdmissibilityWatch watch)
{
	semanticsWatch.emplace_back(watch);
}

std::pair<size_t, size_t> Argument::getDefenseWatch(size_t attack_index) const
{
	assert(attack_index < defenseWatch.size());
	return defenseWatch[attack_index];
}

void Argument::setDefenseWatch(size_t attack_index, size_t defeated_argument_index, size_t defending_attack_index)
{
	if (defenseWatch.size() <= attack_index)
		defenseWatch.resize(attackedBy.size(), std::pair<size_t, size_t>(std::numeric_limits<size_t>::max(), std::numeric_limits<size_t>::max()));
	defenseWatch[attack_index] = { defeated_argument_index, defending_attack_index };
}

size_t Argument::getDefeatingAttackHint() const
{
	return defeatingAttackHint;
}

void Argument::setDefeatingAttackHint(size_t const& index)
{
	defeatingAttackHint = index;
}

Clause* Argument::getReason()
{
	return reason;
}

void Argument::reset(Instance& instance)
{
	#ifdef TRACE
		cout << "\tReset " << getName() << endl;
	#endif
	value = 0;
	dl = std::numeric_limits<ID>::max();
	//Keep the literal table in sync with the value field
	litValueStorage[id << 1] = 0;
	litValueStorage[(id << 1) | 1] = 0;

	//We release the reason now, while it is still cached
	if (reason != nullptr)
	{
		Clause* const oldReason = reason;
		reason = nullptr;
		if (oldReason->decrementUseCounter())
			instance.recycleClause(*oldReason);
	}
}
