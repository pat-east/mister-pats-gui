#!/usr/bin/env ruby
# The syntax of every YAML file of the repository (tools/dev/check.sh, step "yaml").
require "yaml"

files = `git ls-files --cached --others --exclude-standard '*.yaml' '*.yml'`.split("\n").reject { |f| f.start_with?("third_party/") }
failed = false
files.each do |file|
  begin
    tree = File.open(file) { |f| Psych.respond_to?(:unsafe_load) ? Psych.unsafe_load(f, filename: file) : Psych.load(f, filename: file) }
  rescue Psych::SyntaxError => e
    puts "error: #{e.message}"
    failed = true
    next
  end
  # An unquoted text with a comma inside { } parses, but is cut off there: its rest becomes a key without a value.
  walk = lambda do |node, at|
    case node
    when Hash
      node.each do |key, value|
        if value.nil? && key.to_s.include?(" ")
          puts "error: #{file}: quote the text before \"#{key}\" (at #{at})"
          failed = true
        end
        walk.call(value, "#{at}/#{key}")
      end
    when Array then node.each { |value| walk.call(value, at) }
    end
  end
  walk.call(tree, "")
end
exit(failed ? 1 : 0)
