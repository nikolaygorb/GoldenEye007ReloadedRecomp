#include "preview.h"
#include "options.h"

#include <rex/cvar.h>
#include <rex/logging.h>

namespace ge::settings::compare
{
  bool Preview::Begin(const Option &option)
  {
    End();
    if (!rex::cvar::SetFlagByName(option.key, option.choices[option.after].value)) return false;
    key_ = option.key;
    original_ = option.choices[option.before].value;
    applied_ = rex::cvar::GetFlagByName(key_);
    return IsLive(option, option.after);
  }

  void Preview::End()
  {
    if (!applied_) return;
    // A concurrent edit in another overlay takes precedence.
    if (rex::cvar::GetFlagByName(key_) == *applied_ && !rex::cvar::SetFlagByName(key_, original_))
      REXLOG_ERROR("Compare graphics: couldn't restore {}", key_);
    applied_.reset();
  }
}
