#pragma once
template<class T> struct Array : std::vector<T> {
    T pop_last() { auto el = this->back(); this->pop_back(); return el; }
    void ordered_remove_at(unsigned i) { this->erase(this->begin()+i); }
};
