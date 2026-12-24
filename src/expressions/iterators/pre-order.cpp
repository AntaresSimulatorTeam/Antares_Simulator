// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <ranges>

#include <antares/expressions/iterators/pre-order.h>
#include <antares/expressions/nodes/ExpressionsNodes.h>

namespace Antares::Expressions::Nodes
{
namespace
{
// Children, left to right (every non-leaf node is a ParentNode)
std::vector<Node*> childrenLeftToRight(Node* node)
{
    if (auto* parent = dynamic_cast<ParentNode*>(node))
    {
        return parent->getOperands();
    }
    return {};
}

// const version
std::vector<const Node*> childrenLeftToRight(const Node* node)
{
    if (const auto* parent = dynamic_cast<const ParentNode*>(node))
    {
        return parent->getConstOperands();
    }
    return {};
}
} // namespace

// Constructor
ASTPreOrderIterator::ASTPreOrderIterator(Node* root)
{
    if (root)
    {
        nodeStack.push(root);
    }
}

// Dereference operator
ASTPreOrderIterator::reference ASTPreOrderIterator::operator*() const
{
    return *nodeStack.top();
}

// Pointer access operator
ASTPreOrderIterator::pointer ASTPreOrderIterator::operator->() const
{
    return nodeStack.top();
}

// Increment operator (pre-order traversal)
ASTPreOrderIterator& ASTPreOrderIterator::operator++()
{
    if (nodeStack.empty())
    {
        return *this;
    }

    Node* current = nodeStack.top();
    nodeStack.pop();

    const auto children = childrenLeftToRight(current);
    // Push children in reverse order to process them in left-to-right order
    for (auto* it: children | std::views::reverse)
    {
        nodeStack.push(it);
    }

    return *this;
}

// Equality comparison
bool ASTPreOrderIterator::operator==(const ASTPreOrderIterator& other) const
{
    if (nodeStack.empty() && other.nodeStack.empty())
    {
        return true;
    }
    if (nodeStack.empty() || other.nodeStack.empty())
    {
        return false;
    }
    return nodeStack.top() == other.nodeStack.top();
}

// Inequality comparison
bool ASTPreOrderIterator::operator!=(const ASTPreOrderIterator& other) const
{
    return !(*this == other);
}

AST::AST(Node* rootNode):
    root(rootNode)
{
}

// Begin iterator
ASTPreOrderIterator AST::begin()
{
    return ASTPreOrderIterator(root);
}

// End iterator (indicating traversal is complete)
ASTPreOrderIterator AST::end()
{
    return ASTPreOrderIterator(nullptr);
}

//
// CONST VERSION
//

// Constructor
ASTPreOrderIteratorConst::ASTPreOrderIteratorConst(const Node* root)
{
    if (root)
    {
        nodeStack.push(root);
    }
}

// Dereference operator
ASTPreOrderIteratorConst::reference ASTPreOrderIteratorConst::operator*() const
{
    return *nodeStack.top();
}

// Pointer access operator
ASTPreOrderIteratorConst::pointer ASTPreOrderIteratorConst::operator->() const
{
    return nodeStack.top();
}

// Increment operator (pre-order traversal)
ASTPreOrderIteratorConst& ASTPreOrderIteratorConst::operator++()
{
    if (nodeStack.empty())
    {
        return *this;
    }

    const Node* current = nodeStack.top();
    nodeStack.pop();

    const auto children = childrenLeftToRight(current);
    // Push children in reverse order to process them in left-to-right order
    for (auto* it: children | std::views::reverse)
    {
        nodeStack.push(it);
    }

    return *this;
}

// Equality comparison
bool ASTPreOrderIteratorConst::operator==(const ASTPreOrderIteratorConst& other) const
{
    if (nodeStack.empty() && other.nodeStack.empty())
    {
        return true;
    }
    if (nodeStack.empty() || other.nodeStack.empty())
    {
        return false;
    }
    return nodeStack.top() == other.nodeStack.top();
}

// Inequality comparison
bool ASTPreOrderIteratorConst::operator!=(const ASTPreOrderIteratorConst& other) const
{
    return !(*this == other);
}

ASTconst::ASTconst(const Node* rootNode):
    root(rootNode)
{
}

// Begin iterator
ASTPreOrderIteratorConst ASTconst::begin()
{
    return ASTPreOrderIteratorConst(root);
}

// End iterator (indicating traversal is complete)
ASTPreOrderIteratorConst ASTconst::end()
{
    return ASTPreOrderIteratorConst(nullptr);
}
} // namespace Antares::Expressions::Nodes
