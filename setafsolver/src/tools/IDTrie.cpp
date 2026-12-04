#include "../../header/tools/IDTrie.hpp"


void IDTrie::insert(ID attackedArgument, vector<ID> const& members)
{
	//Find or create the root node for the attacked argument
	auto node = &rootNodes[attackedArgument];
	if (*node == nullptr)
		*node = &nodeStash.emplace_back();
		
	//Follow or create the path to the leaf node for the members	
	for(auto member : members)
	{
		node = &(*node)->children[member];
		if(*node == nullptr)
			*node = &nodeStash.emplace_back();				
	}

	//Set the leaf node to contain
	(*node)->isContained = true;
}


bool IDTrie::containsSubsetOf(ID attackedArgument, vector<ID> const& members)
{
	//Find the root node for the attacked argument	
	auto rootEntry = rootNodes.find(attackedArgument);
	if (rootEntry == rootNodes.end())
		return false;
	auto rootNode = rootEntry->second;
	
	//Initialize the helper
	nodesToProcess.clear();
	nodesToProcess.emplace_back(rootNode, 0);
		
	while (!nodesToProcess.empty())
	{
		auto [node, index] = nodesToProcess.back();
		nodesToProcess.pop_back();

		//We have found a subset
		if (node->isContained)
			return true;
		
		if(index == members.size())
			continue;

		//Add the current node with incremented index. Case where the current element is not contained but there might still be a subset with the current element.
		nodesToProcess.emplace_back(node, index + 1);		
		auto child = node->children.find(members[index]);
		if (child != node->children.end())
			nodesToProcess.emplace_back(child->second, index + 1);  //The current element is contained. Thus we add it second so that we go depth first
	}

	return false;

}
