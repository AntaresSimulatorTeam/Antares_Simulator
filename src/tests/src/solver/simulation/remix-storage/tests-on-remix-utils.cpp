// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define BOOST_TEST_MODULE remix utils

#define WIN32_LEAN_AND_MEAN

#include <memory>
#include <unit_test_utils.h>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "antares/solver/simulation/remix-storage/remix-utils.h"
#include "antares/solver/simulation/remix-storage/storage-for-remix-interface.h"

using namespace Antares::Solver::Simulation;

class StorageMock: public IStorageForRemix
{
public:
    StorageMock(int id);
    double maxExchange(unsigned hourOfMaxGen, unsigned hourOfMinGen) const override;

    void applyExchange(unsigned, unsigned, double) override
    {
    }

    void update() override;
    const std::vector<double>& initWithdrawal() const override;

    const std::vector<double>& initInjection() const override
    {
        return dummy_;
    }

    std::vector<double>& withdrawal() override;
    int id();

private:
    void checkInput(size_t size) override;

    int id_ = 0;
    std::vector<double> dummy_;
};

StorageMock::StorageMock(int id):
    IStorageForRemix("whatever name"),
    id_(id)
{
}

int StorageMock::id()
{
    return id_;
}

double StorageMock::maxExchange(unsigned, unsigned) const
{
    return 0; // Dummy : unused
}

void StorageMock::update()
{
}

const std::vector<double>& StorageMock::initWithdrawal() const
{
    return dummy_;
}

std::vector<double>& StorageMock::withdrawal()
{
    return dummy_;
}

void StorageMock::checkInput(size_t)
{
}

struct SortingStorageFixture
{
    StorageListSort storage_sort;
};

BOOST_FIXTURE_TEST_SUITE(storage_list_sorting, SortingStorageFixture)

BOOST_AUTO_TEST_CASE(only_one_storage_added_to_list___sorting_operation_is_consistent)
{
    storage_sort.add(2., std::make_shared<StorageMock>(2));

    auto listSortedStorage = storage_sort.makeSortedList();

    BOOST_CHECK_EQUAL(listSortedStorage.size(), 1);
    BOOST_CHECK_EQUAL(std::static_pointer_cast<StorageMock>(listSortedStorage[0])->id(), 2.);
}

BOOST_AUTO_TEST_CASE(five_storage_added_to_list___storage_sorted_depending_on_associated_capa)
{
    storage_sort.add(2., std::make_shared<StorageMock>(2));
    storage_sort.add(5., std::make_shared<StorageMock>(5));
    storage_sort.add(1., std::make_shared<StorageMock>(1));
    storage_sort.add(3., std::make_shared<StorageMock>(3));
    storage_sort.add(4., std::make_shared<StorageMock>(4));

    auto listSortedStorage = storage_sort.makeSortedList();

    BOOST_CHECK_EQUAL(listSortedStorage.size(), 5);
    BOOST_CHECK_EQUAL(std::static_pointer_cast<StorageMock>(listSortedStorage[0])->id(), 5.);
    BOOST_CHECK_EQUAL(std::static_pointer_cast<StorageMock>(listSortedStorage[1])->id(), 4.);
    BOOST_CHECK_EQUAL(std::static_pointer_cast<StorageMock>(listSortedStorage[2])->id(), 3.);
    BOOST_CHECK_EQUAL(std::static_pointer_cast<StorageMock>(listSortedStorage[3])->id(), 2.);
    BOOST_CHECK_EQUAL(std::static_pointer_cast<StorageMock>(listSortedStorage[4])->id(), 1.);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(cyclic_iterator_unit_tests)

BOOST_AUTO_TEST_CASE(when_cyclic_iterator_points_to_empty_container)
{
    std::vector<int> v; // Empty
    CyclicIterator<int> cyclic_it(v);
    BOOST_CHECK(cyclic_it == v.begin());
}

BOOST_AUTO_TEST_CASE(at_construction__cyclic_iterator_points_to_first_element)
{
    std::vector<int> v = {1, 2, 3};
    CyclicIterator<int> cyclic_it(v);
    BOOST_CHECK_EQUAL(*cyclic_it, v[0]);
}

BOOST_AUTO_TEST_CASE(calling_star_operator_allows_changing_underlying_element)
{
    std::vector<int> v = {1, 2, 3};
    CyclicIterator<int> cyclic_it(v);
    *cyclic_it = 7;
    BOOST_CHECK_EQUAL(v[0], 7);
}

BOOST_AUTO_TEST_CASE(incrementing_iterator_makes_it_point_on_next_element)
{
    std::vector<int> v = {1, 2, 3};
    CyclicIterator<int> cyclic_it(v);
    cyclic_it++;
    BOOST_CHECK_EQUAL(*cyclic_it, v[1]);
}

BOOST_AUTO_TEST_CASE(incrementing_iterator_enough_times_makes_it_point_back_to_vector_begin)
{
    std::vector<int> v = {1, 2};
    CyclicIterator<int> cyclic_it(v);
    cyclic_it++;
    cyclic_it++;

    BOOST_CHECK_EQUAL(*cyclic_it, v[0]);
}

BOOST_AUTO_TEST_CASE(incrementing_as_much_cyclic_than_classic_iterators_makes_them_equal)
{
    std::vector<int> v = {1, 2, 3, 4, 5, 6, 7};

    CyclicIterator<int> cyclic_it(v);
    cyclic_it++;
    cyclic_it++;
    cyclic_it++;
    cyclic_it++;

    std::vector<int>::iterator classic_it = v.begin();
    classic_it++;
    classic_it++;
    classic_it++;
    classic_it++;

    BOOST_CHECK(cyclic_it == classic_it);
}

BOOST_AUTO_TEST_CASE(incrementing_cyclic_and_classic_iterators_differnetly_makes_them_different)
{
    std::vector<int> v = {1, 2, 3, 4, 5, 6};

    CyclicIterator<int> cyclic_it(v);
    cyclic_it++;
    cyclic_it++;
    cyclic_it++;

    std::vector<int>::iterator classic_it = v.begin();
    classic_it++;
    classic_it++;

    BOOST_CHECK(cyclic_it != classic_it);
}

BOOST_AUTO_TEST_CASE(calling_delete_current_on_fresh_iterator_deletes_the_first_element)
{
    std::vector<int> v = {1, 2, 3};
    CyclicIterator<int> cyclic_it(v);
    delete_current<int>(cyclic_it);

    std::vector<int> expected = {2, 3};
    BOOST_CHECK(v == expected);
    BOOST_CHECK_EQUAL(*cyclic_it, 2);
}

BOOST_AUTO_TEST_CASE(when_calling_delete_current_on_last_element)
{
    std::vector<int> v = {1, 2, 3};
    CyclicIterator<int> cyclic_it(v);
    cyclic_it++;
    cyclic_it++; // Now cyclic iterator point at last element
    delete_current<int>(cyclic_it);

    std::vector<int> expected = {1, 2};
    BOOST_CHECK(v == expected);
    BOOST_CHECK_EQUAL(*cyclic_it, v[0]);
}

BOOST_AUTO_TEST_CASE(deleting_an_element_in_the_middle_of_the_vector)
{
    std::vector<int> v = {1, 2, 3, 4, 5};
    CyclicIterator<int> cyclic_it(v);
    cyclic_it++;
    cyclic_it++;
    delete_current<int>(cyclic_it);

    std::vector<int> expected = {1, 2, 4, 5};
    BOOST_CHECK(v == expected);
    BOOST_CHECK_EQUAL(*cyclic_it, 4);
}

BOOST_AUTO_TEST_CASE(deleting_an_element_with_iterator_keeps_this_iterator_valid)
{
    std::vector<int> v = {1, 2, 3, 4};
    CyclicIterator<int> cyclic_it(v);
    cyclic_it++;
    cyclic_it++;
    delete_current<int>(cyclic_it);

    // Now v = {1, 2, 4} and cyclic_it points to 4
    *cyclic_it = 7;

    std::vector<int> expected = {1, 2, 7};
    BOOST_CHECK(v == expected);
}

BOOST_AUTO_TEST_SUITE_END()
