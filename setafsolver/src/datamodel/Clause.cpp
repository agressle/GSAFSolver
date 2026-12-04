#include "../../header/datamodel/Clause.hpp"
#include "../../header/datamodel/Argument.hpp"
#include <cassert>
#include <iostream>

using namespace std;

Clause::Clause(ID const& id, size_t const& capacity, ClauseType const& clauseType) : id(id), clauseType(clauseType) { members.reserve(capacity); };
Clause::Clause(ID const& id, ClauseType const& clauseType) : Clause(id, 0, clauseType) {};

void Clause::reset(ClauseType const& clauseType)
{
	firstWatch = 0;
	secondWatch = 0;
	this->clauseType = clauseType;
	lbd = 0;
	members.clear();
}

void Clause::reserveMemberSize(size_t const& size)
{
	members.reserve(size);
}

void Clause::setId(ID const& id)
{
	this->id = id;
}

ID Clause::getId() const
{
	return id;
}

void Clause::setAttacked(Argument& argument, Sign const& sign)
{
	assert(members.size() == 0);
	addArgument(argument, sign);
	argument.addAttackedBy(*this);
}

Argument& Clause::getAttackedArgument() const
{
	assert(members.size() > 0); //Should never be the case
	assert(isAttack() || isSelfAttack()); //Only makes sense for attacks, as learned clauses have no real 'attacked' argument
	return *Argument::argOf(members[0]);
}

void Clause::addArgument(Argument& argument, Sign const& sign)
{
	Lit const lit = argument.lit(sign);

	//Update watches
	if (members.size() < 2)
	{
		//We use the other watched member as blocker.
		//For the first argument, as there is no other yet, we just use the argument itself.
		//If this is the first member, we watch the first member for both watches
		argument.addWatchedIn(*this, sign, members.empty() ? lit : members[0]);
		if (!members.empty())
			secondWatch = 1;
	}
	members.push_back(lit);
}

pair<vector<Lit>::iterator, vector<Lit>::iterator> Clause::getMembersIterator()
{
	assert(members.size() > 0);
	return pair(members.begin(), members.end());
}

Lit Clause::litAt(size_t const& index) const
{
	return members[index];
}

Lit const* Clause::litData() const
{
	return members.data();
}

size_t Clause::getMemberCount() const
{
	return members.size();
}

void Clause::incrementUseCounter()
{
	usageCounter++;
}

bool Clause::decrementUseCounter()
{
	assert(usageCounter > 0);
	usageCounter--;
	return isNotUsed();
}

bool Clause::isNotUsed()
{
	return usageCounter == 0;
}

void Clause::markAsSelfAttack()
{
	assert(clauseType == ClauseType::Attack);
	clauseType = ClauseType::SelfAttack;
}

void Clause::markAsForgotten(size_t const& index)
{
	assert(clauseType == ClauseType::Learned);
	clauseType = ClauseType::Forgotten;
	setForgottenIndex(index);
}

void Clause::setForgottenIndex(size_t const& index)
{
	assert(clauseType == ClauseType::Forgotten);
	indexInForgottenClausesVector = index;
}

size_t Clause::getForgottenIndex() const
{
	assert(clauseType == ClauseType::Forgotten);
	return indexInForgottenClausesVector;
}

unsigned int Clause::getLbd() const
{
	return lbd;
}

void Clause::setLbd(unsigned int lbd)
{
	this->lbd = lbd;
}

bool Clause::isSelfAttack() const
{
	return clauseType == ClauseType::SelfAttack;
}

bool Clause::isForgotten() const
{
	return clauseType == ClauseType::Forgotten;
}

bool Clause::isAttack() const
{
	return clauseType == ClauseType::Attack;
}

Argument* Clause::getBlockingMember() const
{
	assert(clauseType == ClauseType::Attack);
	auto begin = members.begin();
	auto end = members.end();
	begin++; //Skip attacked argument
	for (; begin != end; begin++)
		if (Argument::argValue(*begin) == -1)
			return Argument::argOf(*begin);
	return nullptr;
}

size_t Clause::getFirstWatch()
{
	return firstWatch;
}


size_t Clause::getSecondWatch()
{
	return secondWatch;
}

bool Clause::setWatch(bool const& isFirst, size_t const& index)
{
	size_t* oldWatch = isFirst ? &firstWatch : &secondWatch;
	if (*oldWatch == index)
		return false; //Nothing to do

	//Update watches
	Argument::argOf(members[*oldWatch])->removeWatchedIn(*this, Argument::signOf(members[*oldWatch])); //We don't care for the bool returned as we will increment the use counter again next line
	Argument::argOf(members[index])->addWatchedIn(*this, Argument::signOf(members[index]), members[isFirst ? secondWatch : firstWatch]);
	*oldWatch = index;
	return true;
}

void Clause::moveWatch(bool const& isFirst, size_t const& index)
{
	(isFirst ? firstWatch : secondWatch) = index;

	//The caller must remove the entry of the old watch. Thus, the usage counter stays the same and we add the new entry to the watch list of the literal
	Argument::watchListOf(members[index]).push_back(Watch{ this, members[isFirst ? secondWatch : firstWatch] });
}

void Clause::removeWatches()
{
	if (secondWatch != firstWatch)
		Argument::argOf(members[secondWatch])->removeWatchedIn(*this, Argument::signOf(members[secondWatch]));
	Argument::argOf(members[firstWatch])->removeWatchedIn(*this, Argument::signOf(members[firstWatch]));
}

void Clause::printTrace()
{
	bool isFirst = true;
	for (auto lit : members)
	{
		if (isFirst)
			isFirst = false;
		else
			cout << " ";

		if (Argument::signOf(lit) == -1)
			cout << "-";
		cout << Argument::argOf(lit)->getName();
	}
}
