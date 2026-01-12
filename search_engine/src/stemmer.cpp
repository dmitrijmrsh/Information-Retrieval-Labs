#include "../include/stemmer.hpp"

void FakeStemmer::stem(std::string& word) {
  return;
}

bool PorterStemmer::isVowel(int i) const {
  if (i < 0 || i > end) { 
    return false;
  }

  char c = word[i];
  
  if (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u') { 
    return true;
  }

  if (c == 'y') {
    if (i == 0) { 
      return false; 
    }

    char prev = word[i - 1];
    bool prevIsVowel = (prev == 'a' || prev == 'e' || prev == 'i' || prev == 'o' || prev == 'u');

    return !prevIsVowel;
  }

  return false;
}

int PorterStemmer::getMeasure(int limit) const {
  int m = 0;
  bool prevVowel = false;

  for (int i = 0; i <= limit; ++i) {
    bool currVowel = isVowel(i);

    if (!currVowel && prevVowel) {
      ++m;
    }

    prevVowel = currVowel;
  }

  return m;
}

bool PorterStemmer::mCondition(int minM) const {
  return getMeasure(j) >= minM; 
}

bool PorterStemmer::hasVowel() const {
  for (int i = 0; i <= j; ++i) {
    if (isVowel(i)) { 
      return true; 
    }
  }

  return false;
}

bool PorterStemmer::isDoubleConsonant(int i) const {
  if (i < 1 || isVowel(i) || isVowel(i - 1)) { 
    return false; 
  }

  return (word[i] == word[i - 1]);
}

bool PorterStemmer::isCVC(int i) const {
  if (i < 2 || isVowel(i) || !isVowel(i - 1) || isVowel(i - 2)) { 
    return false; 
  }

  char c = word[i];

  return !(c == 'w' || c == 'x' || c == 'y');
}

bool PorterStemmer::endsWith(const std::string& w, const std::string& suffix) const {
  if (w.size() < suffix.size()) { 
    return false; 
  }

  return w.compare(w.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool PorterStemmer::replaceSuffixIfMeasure(std::string& w, const std::string& suffix, const std::string& replacement, int minM) {
  if (!endsWith(w, suffix)) { 
    return false; 
  }

  size_t suffixLen = suffix.size();
  size_t currentSize = w.size();

  j = static_cast<int>(currentSize - suffixLen - 1);

  if (mCondition(minM)) {
    w.replace(currentSize - suffixLen, suffixLen, replacement);

    end = static_cast<int>(w.size() - 1);

    return true;
  }

  return false;
}

bool PorterStemmer::replaceSuffixIfVowel(std::string& w, const std::string& suffix, const std::string& replacement) {
  if (!endsWith(w, suffix)) { 
    return false; 
  }

  size_t suffixLen = suffix.size();
  size_t currentSize = w.size();

  j = static_cast<int>(currentSize - suffixLen - 1);

  if (hasVowel()) {
    w.resize(currentSize - suffixLen);
    w += replacement;
    end = static_cast<int>(w.size() - 1);
    return true;
  }

  return false;
}

void PorterStemmer::step1() {
  if (end < 0) { 
    return; 
  }

  if (endsWith(word, "sses")) {
    word.resize(word.size() - 2);
    end -= 2;
  } else if (endsWith(word, "ies")) {
    word.resize(word.size() - 3);
    word += 'i';
    end -= 2;
  } else if (endsWith(word, "ss")) {
  } else if (endsWith(word, "s")) {
    if (end > 0 && word.at(end - 1) != 's') {
      word.pop_back();
      end--;
    }
  }

  bool rule1bApplied = false;

  if (endsWith(word, "eed")) {
    replaceSuffixIfMeasure(word, "eed", "ee", 0);
  } else {
    if (endsWith(word, "ed")) {
      if (replaceSuffixIfVowel(word, "ed", "")) rule1bApplied = true;
    } else if (endsWith(word, "ing")) {
      if (replaceSuffixIfVowel(word, "ing", "")) rule1bApplied = true;
    }
  }

  if (rule1bApplied) {
    char last = word.back();

    if (endsWith(word, "at") || endsWith(word, "bl") || endsWith(word, "iz")) {
      word += 'e';
      end++;
    } else if (isDoubleConsonant(end) && !(last == 'l' || last == 's' || last == 'z')) {
      word.pop_back();
      end--;
    } else if (getMeasure(end) == 1 && isCVC(end)) {
      word += 'e';
      end++;
    }
  }

  if (end > 0 && word.back() == 'y') {
    j = end - 1;

    if (hasVowel()) {
      word.back() = 'i';
    }
  }
}

void PorterStemmer::step2() {
  if (word.size() <= 2) { 
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ational", "ate", 0)) { 
    return; 
  }

  if (replaceSuffixIfMeasure(word, "tional", "tion", 0)) { 
    return; 
  }

  if (replaceSuffixIfMeasure(word, "enci", "ence", 0)) { 
    return; 
  }

  if (replaceSuffixIfMeasure(word, "anci", "ance", 0)) { 
    return; 
  }

  if (replaceSuffixIfMeasure(word, "izer", "ize", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "abli", "able", 0)){
    return; 
  }

  if (replaceSuffixIfMeasure(word, "alli", "al", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "entli", "ent", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "eli", "e", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ousli", "ous", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ization", "ize", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ation", "ate", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ator", "ate", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "alism", "al", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "iveness", "ive", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "fulness", "ful", 0)) {
    return; 
  }
  
  if (replaceSuffixIfMeasure(word, "ousness", "ous", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "aliti", "al", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "iviti", "ive", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "biliti", "ble", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "logi", "log", 0)) {
    return; 
  }
}

void PorterStemmer::step3() {
  if (word.size() <= 2) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "icate", "ic", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ative", "", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "alize", "al", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "iciti", "ic", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ical", "ic", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ful", "", 0)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ness", "", 0)) {
    return; 
  }
}

void PorterStemmer::step4() {
  if (word.size() <= 2) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "al", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ance", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ence", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "er", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ic", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "able", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ible", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ant", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ement", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ment", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ent", "", 1)) {
    return; 
  }

  if (endsWith(word, "ion")) {
    j = (int)word.size() - 4;

    if (j >= 0 && (word[j] == 's' || word[j] == 't')) {
      if (mCondition(1)) {
        word.resize(word.size() - 3);
        end -= 3;
        return;
      }
    }
  }

  if (replaceSuffixIfMeasure(word, "ou", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ism", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ate", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "iti", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ous", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ive", "", 1)) {
    return; 
  }

  if (replaceSuffixIfMeasure(word, "ize", "", 1)) {
    return; 
  }
}

void PorterStemmer::step5() {
  if (end < 0) return;

  if (word.back() == 'e') {
    j = end - 1;
    int m = getMeasure(j);

    if (m > 1 || (m == 1 && !isCVC(end - 1))) {
      word.pop_back();
      end--;
    }
  }

  if (word.size() > 1 && word.back() == 'l' && word[word.size() - 2] == 'l') {
    j = end - 1;
    if (getMeasure(j) > 1) {
      word.pop_back();
      end--;
    }
  }
}

void PorterStemmer::stem(std::string& inputWord) {
  word = std::move(inputWord);

  end = static_cast<int>(word.length() - 1);

  if (word.size() <= 2) {
    inputWord = std::move(word);
    return;
  }

  step1();
  step2();
  step3();
  step4();
  step5();

  inputWord = std::move(word);
}