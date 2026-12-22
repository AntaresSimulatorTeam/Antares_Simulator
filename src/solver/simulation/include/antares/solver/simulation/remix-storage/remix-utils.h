// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <algorithm>
#include <vector>

namespace Antares::Solver::Simulation
{
template<typename T>
class CyclicIterator final
{
public:
    CyclicIterator(std::vector<T>& v);
    CyclicIterator& operator++(int);
    T& operator*();
    bool operator==(const std::vector<T>::iterator& other) const;

private:
    template<typename U>
    friend CyclicIterator<U>& delete_current(CyclicIterator<U>& it);

    void back_to_begin();

    std::vector<T>& v_;
    std::vector<T>::iterator it_;
};

template<typename T>
CyclicIterator<T>::CyclicIterator(std::vector<T>& v):
    v_(v),
    it_(v.begin())
{
}

template<typename T>
CyclicIterator<T>& CyclicIterator<T>::operator++(int)
{
    it_++;
    back_to_begin();
    return *this;
}

template<typename T>
T& CyclicIterator<T>::operator*()
{
    return *it_;
}

template<typename T>
bool CyclicIterator<T>::operator==(const typename std::vector<T>::iterator& other) const
{
    return it_ == other;
}

template<typename T>
void CyclicIterator<T>::back_to_begin()
{
    if (it_ == v_.end())
    {
        it_ = v_.begin();
    }
}

template<typename T>
CyclicIterator<T>& delete_current(CyclicIterator<T>& cyclicIt)
{
    cyclicIt.it_ = cyclicIt.v_.erase(cyclicIt.it_);
    cyclicIt.back_to_begin();
    return cyclicIt;
}

}; // namespace Antares::Solver::Simulation
