#include <string>
#include "../../header/datamodel/Semantics.hpp"
using namespace std;


Semantics::Semantics(SemanticsType const& type) : type(type) {};
Semantics::Semantics() : Semantics(stable) {};


Semantics::SemanticsType const& Semantics::getType() const
{
	return type;
}

optional<Semantics> Semantics::tryParse(char* const& s)
{
	static string semanticsTypeStableString = "Stable";
	static string semanticsTypeAdmissibleString = "Admissible";

	if (!semanticsTypeStableString.compare(s))
		return Semantics(stable);	

	if (!semanticsTypeAdmissibleString.compare(s))
		return Semantics(admissible);

	return {};
}

