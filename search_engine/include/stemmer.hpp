#pragma once

#include <string>
#include <string_view>
#include <vector>

class IStemmer {
  public:
    virtual ~IStemmer() = default;
    virtual void stem(std::string& word) = 0;
};

class PorterStemmer : public IStemmer {
  private:
    std::string word;
    int end;
    int j;

    bool isVowel(int i) const;
    int getMeasure(int limit) const;
    bool mCondition(int minM) const;
    bool hasVowel() const;
    bool isDoubleConsonant(int i) const;
    bool isCVC(int i) const;
    bool endsWith(const std::string& w, const std::string& suffix) const;
    bool replaceSuffixIfMeasure(std::string& w, const std::string& suffix, const std::string& replacement, int minM);
    bool replaceSuffixIfVowel(std::string& w, const std::string& suffix, const std::string& replacement);

    void step1();
    void step2();
    void step3();
    void step4();
    void step5();

  public:
    void stem(std::string& inputWord) override;
    PorterStemmer() = default;
};

class FakeStemmer : public IStemmer {
  public:
    void stem(std::string& word) override;
    ~FakeStemmer() = default;
};