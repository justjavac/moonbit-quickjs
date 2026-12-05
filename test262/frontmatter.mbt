///|
/// Expected error specification from a Test262 `negative:` frontmatter block.
#derive(Eq, Debug)
pub(all) struct NegativeSpec {
  phase : String
  error_type : String
}

///|
/// Parsed metadata from a Test262 `/*--- ... ---*/` YAML frontmatter block.
#derive(Eq, Debug)
pub(all) struct TestMetadata {
  flags : Array[String]
  includes : Array[String]
  features : Array[String]
  negative : NegativeSpec?
}

///|
/// Returns whether the metadata contains the given flag (e.g. `onlyStrict`).
pub fn TestMetadata::has_flag(self : TestMetadata, flag : String) -> Bool {
  self.flags.contains(flag)
}

///|
/// Returns whether the metadata declares the given Test262 feature name.
pub fn TestMetadata::has_feature(self : TestMetadata, feature : String) -> Bool {
  self.features.contains(feature)
}

///|
/// Strips surrounding whitespace, inline comments, and optional single/double quotes.
fn clean_yaml_scalar(raw : StringView) -> String {
  let trimmed = raw.trim(chars=" \t\r\n")
  let without_comment = match trimmed.find("#") {
    Some(idx) => trimmed[:idx].trim(chars=" \t\r\n")
    None => trimmed
  }
  let stripped = match without_comment.strip_prefix("\"") {
    Some(rest) =>
      match rest.strip_suffix("\"") {
        Some(inner) => inner
        None => without_comment
      }
    None =>
      match without_comment.strip_prefix("'") {
        Some(rest) =>
          match rest.strip_suffix("'") {
            Some(inner) => inner
            None => without_comment
          }
        None => without_comment
      }
  }
  stripped.to_owned()
}

///|
/// Parses an inline YAML list such as `[onlyStrict, async]` into `out`.
fn parse_inline_list(raw : StringView, out : Array[String]) -> Unit {
  let trimmed = raw.trim(chars=" \t\r\n")
  guard trimmed.strip_prefix("[") is Some(after_open) else { return }
  let inner = match after_open.find("]") {
    Some(close_idx) => after_open[:close_idx]
    None => after_open
  }
  for item in inner.split(",") {
    let value = clean_yaml_scalar(item)
    if value.length() > 0 {
      out.push(value)
    }
  }
}

///|
/// Counts leading ASCII spaces or tabs on a YAML line.
fn leading_indent(line : StringView) -> Int32 {
  let mut count = 0
  for ch in line {
    if ch == ' ' || ch == '\t' {
      count += 1
    } else {
      break
    }
  }
  count
}

///|
/// Extracts and parses the Test262 `/*--- ... ---*/` YAML frontmatter block.
pub fn parse_frontmatter(source : String) -> TestMetadata {
  let flags : Array[String] = []
  let includes : Array[String] = []
  let features : Array[String] = []
  let mut neg_phase : String? = None
  let mut neg_type : String? = None

  guard source.find("/*---") is Some(start_idx) else {
    return { flags, includes, features, negative: None, }
  }
  let after_start = source[start_idx + 5:]
  guard after_start.find("---*/") is Some(end_idx) else {
    return { flags, includes, features, negative: None, }
  }
  let body = after_start[:end_idx]
    .to_owned()
    .replace_all(old="\r\n", new="\n")
    .replace_all(old="\r", new="\n")

  // Active top-level YAML section: "", "flags", "includes", "features", "negative"
  let mut section = ""
  for line in body.split("\n") {
    let trimmed = line.trim(chars=" \t")
    if trimmed.length() == 0 || trimmed.has_prefix("#") {
      continue
    }
    let indent = leading_indent(line)
    if indent == 0 {
      section = ""
      match trimmed.find(":") {
        Some(colon_idx) => {
          let key = trimmed[:colon_idx].trim(chars=" \t").to_owned()
          let value = trimmed[colon_idx + 1:].trim(chars=" \t")
          match key {
            "flags" => {
              section = "flags"
              if value.has_prefix("[") {
                parse_inline_list(value, flags)
                section = ""
              }
            }
            "includes" => {
              section = "includes"
              if value.has_prefix("[") {
                parse_inline_list(value, includes)
                section = ""
              }
            }
            "features" => {
              section = "features"
              if value.has_prefix("[") {
                parse_inline_list(value, features)
                section = ""
              }
            }
            "negative" => section = "negative"
            _ => ()
          }
        }
        None => ()
      }
    } else {
      match section {
        "flags" =>
          if trimmed.strip_prefix("-") is Some(rest) {
            let item = clean_yaml_scalar(rest)
            if item.length() > 0 {
              flags.push(item)
            }
          }
        "includes" =>
          if trimmed.strip_prefix("-") is Some(rest) {
            let item = clean_yaml_scalar(rest)
            if item.length() > 0 {
              includes.push(item)
            }
          }
        "features" =>
          if trimmed.strip_prefix("-") is Some(rest) {
            let item = clean_yaml_scalar(rest)
            if item.length() > 0 {
              features.push(item)
            }
          }
        "negative" =>
          match trimmed.find(":") {
            Some(colon_idx) => {
              let subkey = trimmed[:colon_idx].trim(chars=" \t").to_owned()
              let subval = clean_yaml_scalar(trimmed[colon_idx + 1:])
              match subkey {
                "phase" => neg_phase = Some(subval)
                "type" => neg_type = Some(subval)
                _ => ()
              }
            }
            None => ()
          }
        _ => ()
      }
    }
  }

  let negative = match (neg_phase, neg_type) {
    (Some(phase), Some(error_type)) => Some({ phase, error_type, })
    _ => None
  }
  { flags, includes, features, negative, }
}
