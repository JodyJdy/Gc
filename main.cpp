#include "include/object.h"

#include <iostream>

int main() {
    Type* personType = makeType(
        "Person",
        {makeField("active", BOOL), makeField("age", INT_32),
         makeSelfField("next")});
    ArrayType* scoresType = makeArrayType("Scores", 3, INT_16);
    ArrayType* friendsType =
        makeArrayType("Friends", 2, OBJECT, POINTER, personType);

    char* aliceMemory = new char[objectSize(personType)];
    char* bobMemory = new char[objectSize(personType)];
    char* scoresMemory = new char[objectSize(scoresType)];
    char* friendsMemory = new char[objectSize(friendsType)];

    Object* alice = initializeObject(aliceMemory, personType);
    Object* bob = initializeObject(bobMemory, personType);
    Object* scores = initializeObject(scoresMemory, scoresType);
    Object* friends = initializeObject(friendsMemory, friendsType);

    GcValue active{};
    active.type = BOOL;
    active.value.b = true;
    write_field(alice, 0, active);

    GcValue age{};
    age.type = INT_32;
    age.value.i32 = 18;
    write_field(alice, 1, age);

    GcValue next{};
    next.type = OBJECT;
    next.value.obj = bob;
    write_field(alice, 2, next);

    GcValue score{};
    score.type = INT_16;
    score.value.i16 = 100;
    write_item(scores, 0, score);
    score.value.i16 = 95;
    write_item(scores, 1, score);
    score.value.i16 = 88;
    write_item(scores, 2, score);

    GcValue friendValue{};
    friendValue.type = OBJECT;
    friendValue.value.obj = alice;
    write_item(friends, 0, friendValue);
    friendValue.value.obj = bob;
    write_item(friends, 1, friendValue);

    const GcValue readAge = read_field(alice, 1);
    const GcValue readNext = read_field(alice, 2);
    const GcValue readScore = read_item(scores, 1);
    const GcValue readFriend = read_item(friends, 0);
    const bool passed = readAge.value.i32 == 18 &&
                        readNext.value.obj == bob && readScore.value.i16 == 95 &&
                        readFriend.value.obj == alice;

    std::cout << "Person: ";
    alice->print();
    std::cout << "Scores: ";
    scores->print();
    std::cout << "Friends: ";
    friends->print();
    std::cout << (passed ? "All tests passed\n" : "Test failed\n");

    alice->~Object();
    bob->~Object();
    scores->~Object();
    friends->~Object();
    delete[] aliceMemory;
    delete[] bobMemory;
    delete[] scoresMemory;
    delete[] friendsMemory;

    for (Field* field : personType->fields) {
        delete field;
    }
    delete personType;
    delete scoresType;
    delete friendsType;

    return passed ? 0 : 1;
}
